/* Test 160 (CD VOICES, work/cdvoice/SPEC2.md). See cdvoice.h. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "xsdk/kernel.h"
#include "xsdk/thread.h"

#include "card.h"
#include "cdvoice.h"
#include "cv1k.h"
#include "launch.h"
#include "ps2music.h"
#include "romload.h"
#include "settings.h"
#include "xplat.h"

extern uint64_t frame_count;

#define CDV_THREAD 5            /* FILE_THREAD's hardware thread, like ps2music */
#define CDV_MAGIC "CDVO"
#define CDV_VER 1u
#define CDV_RATE 44100u
#define CDV_CH 2u
#define CDV_FIRST 128u
#define CDV_COUNT 66u
#define CDV_HDR 32u
#define CDV_ENT 16u
#define CDV_VOICES 8            /* host voices at once (spec) */
#define CDV_ALT_N 5
#define CDV_LRQ 128             /* log records (power of two) */
#define CDV_HEAD_FRAMES 22050u  /* 0.5 s at 44.1 kHz (test 171: was 0.25 s; a tail read took 388 ms in test 170) */
#define CDV_RQ 32               /* tail request ring (power of two) */

struct cdv_ent {
	uint32_t cd_off, cd_frames, match_off, match_frames;
};

struct cdv_alt {
	int16_t *pcm;          /* 16 kHz mono, decoded by ymz_decode_phrase */
	uint32_t frames;
	int phrase;
};

static const struct { uint8_t p, q; } alt_map[CDV_ALT_N] = {
	{130, 160}, {133, 162}, {135, 163}, {138, 161}, {144, 164},
};

static volatile int m_state = CDV_NONE;
static char m_why[64] = "NO CDVOICE.BIN";
static volatile int m_voices_cd;    /* 1 = VOICES CD */
static volatile int m_match_cd;     /* 1 = MATCH CD (else MATCH ARCADE) */
static volatile int m_alt;          /* 1 = ALT TAKES ON */
static volatile int m_rom_ready;

static uint32_t m_file_bytes;
static struct cdv_ent m_ent[CDV_COUNT];
static struct cdv_head {
	const int16_t *cd, *match;
	uint32_t cd_n, match_n; /* head frames */
} m_head[CDV_COUNT];
static struct cdv_alt m_alt_take[CDV_ALT_N];
static HANDLE m_fh;
static int16_t *m_tail[CDV_VOICES];

struct tail_rq {
	uint32_t gen;
	uint8_t slot;
	uint32_t off;    /* file byte offset */
	uint32_t frames; /* tail frames */
};
static struct tail_rq rq[CDV_RQ];
static volatile unsigned rq_w, rq_r;
static volatile uint32_t slot_want[CDV_VOICES];
static volatile uint32_t slot_ready[CDV_VOICES];
static uint32_t m_gen; /* sound thread only */

static volatile uint32_t st_tails, st_max_us, st_late, st_rd_fail, st_rq_lost, st_keep;
static volatile uint32_t st_slow_us, st_slow_kb;
static volatile unsigned st_slow_w, st_slow_seen;

/* ---- the sound thread: host voices ------------------------------------------------------------------------------- */

struct voice {
	uint8_t on, is_test, ch;
	uint8_t cat, att;              /* latched at key-on (chip_sample: (ga&&att==1 ? ga : g)[cat]) */
	uint8_t phrase;                /* keyed phrase p: ymz_phrase_k[p] read live (hush follows ymz_hush_keyed) */
	uint8_t vol2, pan;             /* current (followed live) */
	uint8_t src16;                 /* 1 = 16 kHz arcade take (1:3 polyphase), 0 = 44.1 kHz CD clip (sinc) */
	uint8_t g_init;                /* 0 until the first mixed output sample snaps v->g to the gain (no attack ramp) */
	const int16_t *pcm;            /* interleaved stereo for CD, mono for arcade (head for streamed CD) */
	uint32_t frames;               /* source frames (full clip) */
	uint32_t head_n;               /* head frames in pcm (== frames for alt / short CD) */
	uint32_t gen;                  /* tail generation, 0 when no tail needed */
	uint32_t v;                    /* source frame position (integer) */
	uint32_t acc;                  /* 44.1k: accumulator mod 48000; 16k: 0,1,2 subphase */
	uint64_t start_m;              /* output frame to start at */
	float g;                       /* smoothed gain (snapped on first sample, then 1/256 per sample for changes) */
};

static struct voice vv[CDV_VOICES];
static uint64_t out_step, m_taken;
static volatile unsigned cut_req;
static unsigned cut_seen;

/* 16 kHz -> 48 kHz 1:3 polyphase (FIX6 point 5): 32-tap Kaiser-windowed sinc, cutoff 0.45 of the 16 kHz input rate,
 * 3 phases, like sndout.c's kernel. */
#define ALT_TAPS 32
#define ALT_HALF 15
static float k16[3][ALT_TAPS];

/* log records (sound thread -> game thread) */
enum { LR_BOOT, LR_START, LR_LATE };
static struct lrec {
	uint8_t type, phrase, q, variant, is_test, ch, alt;
	uint32_t f;
} lrq[CDV_LRQ];
static volatile unsigned lr_w, lr_r;
static unsigned lr_lost;

static void lr_push(int type, int phrase, int q, int variant, int is_test, int ch, int alt, uint32_t f)
{
	const unsigned w = lr_w;

	if (w - __atomic_load_n(&lr_r, __ATOMIC_ACQUIRE) >= CDV_LRQ) {
		lr_lost++;
		return;
	}
	lrq[w & (CDV_LRQ - 1)] = (struct lrec){(uint8_t)type, (uint8_t)phrase, (uint8_t)q, (uint8_t)variant,
	                                       (uint8_t)is_test, (uint8_t)ch, (uint8_t)alt, f};
	__atomic_store_n(&lr_w, w + 1, __ATOMIC_RELEASE);
}

static int16_t sat16(int32_t x)
{
	return (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
}

static int alt_q(int p)
{
	int i;

	for (i = 0; i < CDV_ALT_N; i++)
		if (alt_map[i].p == p)
			return alt_map[i].q;
	return p;
}

static const struct cdv_alt *alt_take(int q)
{
	int i;

	for (i = 0; i < CDV_ALT_N; i++)
		if (m_alt_take[i].phrase == q)
			return &m_alt_take[i];
	return NULL;
}

static void voice_stop(struct voice *v)
{
	v->on = 0;
	v->pcm = NULL;
}

void cdvoice_clear(void)
{
	int i;

	for (i = 0; i < CDV_VOICES; i++)
		voice_stop(&vv[i]);
}

void cdvoice_slot_hook(int load, int slot, uint64_t time)
{
	(void)slot;
	(void)time;
	if (load)
		cdvoice_clear();
}

/* Mirrors ymz770.c chip_sample + final_stage per channel (FIX6 point 2). The chip is MONO (one mixr; sndout copies it
 * to both output channels) and pan is a plain gain factor (latch.pan = data << 3, so 0x08 -> 64 = x0.5). Both clip
 * output channels get the same gain; the clip's own L/R is preserved by multiplying each by that same gain.
 *   smpl = (smpl * (volume>>17)) >> 7;  (volume>>17 == 1 for keyed voice)
 *   smpl = (smpl * volume2) >> 7;
 *   v    = (smpl * pan) >> 7;
 *   mixs += (s32)(((s64)v * (((ga&&att==1 ? ga : g)[cat] * gk) >> 8)) >> 15);
 *   final_stage: if (mute) return 0; mixr *= vlma; mixr >>= 7 - bsl;
 * CD clips are level-matched to ymz_decode_phrase raw samples (= smpl), so:
 *   gain = (vol2/128) * (pan/128) * (cat_gain/32768) * (gk/256) * (vlma / 2^(7-bsl)), 0 when muted.
 * cat/att latched at key-on (spec); gk = ymz_phrase_k[keyed phrase p] read live so ymz_hush_keyed/attract hush
 * (factor 0) silences host voices like the chip. board voices take the chip's ramped gain (test 164: faded out while
 * the sound test chip plays, like the chip's own voices); the is_test branch stays on ymz_gain_test. */
static float voice_gain(struct voice *v)
{
	u8 vol2 = v->vol2, pan = v->pan, cat_i, att_i, mute = 0, vlma = 0, bsl = 0;
	s32 cg;
	u16 gk;

	ymz_voice_info(v->is_test, v->ch, &vol2, &pan, &cat_i, &att_i, &mute, &vlma, &bsl);
	v->vol2 = vol2;
	v->pan = pan;
	if (mute)
		return 0.0f;
	if (v->is_test)
		cg = ymz_gain_test[v->cat < YMZ_CATS ? v->cat : 0];
	else
		cg = ymz_board_gain(v->att == 1, v->cat < YMZ_CATS ? v->cat : 0);
	gk = ymz_phrase_k[v->phrase]; /* keyed phrase p, live */
	return (float)vol2 * (1.0f / 128.0f) * (float)pan * (1.0f / 128.0f) *
	       (float)cg * (1.0f / 32768.0f) * (float)gk * (1.0f / 256.0f) *
	       (float)vlma / (float)(1 << (7 - (bsl & 7)));
}

static struct voice *voice_alloc(int is_test, int ch)
{
	int i, free_i = -1;

	for (i = 0; i < CDV_VOICES; i++) {
		if (vv[i].on && vv[i].is_test == (uint8_t)is_test && vv[i].ch == (uint8_t)ch) {
			voice_stop(&vv[i]);
			return &vv[i];
		}
	}
	for (i = 0; i < CDV_VOICES; i++)
		if (!vv[i].on) {
			free_i = i;
			break;
		}
	if (free_i < 0)
		free_i = 0;
	voice_stop(&vv[free_i]);
	return &vv[free_i];
}

static void start_voice(int is_test, int ch, int phrase, int q, int variant, const int16_t *pcm, uint32_t frames,
                        uint32_t head_n, uint32_t tail_off, int src16)
{
	struct voice *v;
	u8 vol2 = 0, pan = 64, cat = 0, att = 0, mute = 0, vlma = 0, bsl = 0;
	uint64_t t;
	uint32_t gen = 0;
	unsigned slot;

	if (!pcm || !frames)
		return;
	/* sndout.c: "Output lags the chip by 16 input samples"; start at key-on chip time + 16 chip samples (FIX6 point 4). */
	t = ymz_chip_time() + 16ULL * CPU_HZ / ymz_rate();
	ymz_voice_hush(is_test, ch); /* output only: voice_hush, applied at block start; chip state untouched */
	ymz_voice_info(is_test, ch, &vol2, &pan, &cat, &att, &mute, &vlma, &bsl);
	v = voice_alloc(is_test, ch);
	slot = (unsigned)(v - vv);
	if (!src16 && frames > head_n) {
		gen = ++m_gen;
		if (!gen)
			gen = m_gen = 1; /* never 0 */
		__atomic_store_n(&slot_want[slot], gen, __ATOMIC_RELEASE);
		{
			const unsigned w = rq_w;
			if (w - __atomic_load_n(&rq_r, __ATOMIC_ACQUIRE) >= CDV_RQ) {
				__atomic_fetch_add(&st_rq_lost, 1, __ATOMIC_RELAXED);
			} else {
				rq[w & (CDV_RQ - 1)] = (struct tail_rq){gen, (uint8_t)slot, tail_off, frames - head_n};
				__atomic_store_n(&rq_w, w + 1, __ATOMIC_RELEASE);
			}
		}
	} else {
		__atomic_store_n(&slot_want[slot], 0, __ATOMIC_RELEASE);
	}
	v->on = 1;
	v->is_test = (uint8_t)is_test;
	v->ch = (uint8_t)ch;
	v->cat = ymz_phrase_cat[phrase & 0xFF]; /* chip sets c->cat at block start, after this hook: latch the new phrase's */
	v->att = att;                            /* chip sets c->att in the key-on branch before the hook: already the new one */
	v->phrase = (uint8_t)phrase; /* keyed phrase p, for live ymz_phrase_k[p] */
	v->vol2 = vol2;
	v->pan = pan;
	v->src16 = (uint8_t)src16;
	v->pcm = pcm;
	v->frames = frames;
	v->head_n = head_n;
	v->gen = gen;
	v->v = 0;
	v->acc = 0;
	v->start_m = (t * 65536 + out_step - 1) / out_step; /* exact output sample, like ps2music ev_push */
	v->g = 0.0f;
	v->g_init = 0; /* first mixed sample snaps to gain (no fade-in); 1/256 smoothing after that */
	lr_push(LR_START, phrase, q, variant, is_test, ch, q != phrase, (uint32_t)frame_count);
}

/* Key-on hook (sound thread, inside ymz_run at write's chip time). Decides whether to replace this key-on. */
static void keyon_hook(int is_test, int ch, u8 phrase)
{
	const int p = phrase;
	int q = p;
	const struct cdv_ent *e;
	const struct cdv_head *h;
	const struct cdv_alt *a;

	if (p < (int)CDV_FIRST || p >= (int)(CDV_FIRST + CDV_COUNT))
		return;
	if (m_alt && p != 130 && p != 133 && p != 135 && p != 138 && p != 144) {
		/* not an ALT-mapped phrase; q stays p */
	} else if (m_alt) {
		q = alt_q(p);
	}
	/* source selection per spec */
	if (m_voices_cd && m_state == CDV_OK) {
		const int use_cd = m_match_cd;
		const unsigned idx = (unsigned)(q - CDV_FIRST);
		e = &m_ent[idx];
		h = &m_head[idx];
		if (use_cd) {
			if (e->cd_off && e->cd_frames && h->cd)
				start_voice(is_test, ch, p, q, 1, h->cd, e->cd_frames, h->cd_n, e->cd_off + h->cd_n * 4, 0);
		} else {
			if (e->match_off) {
				if (e->match_frames && h->match)
					start_voice(is_test, ch, p, q, 0, h->match, e->match_frames, h->match_n,
					            e->match_off + h->match_n * 4, 0);
			} else if (e->cd_off && e->cd_frames && h->cd) {
				start_voice(is_test, ch, p, q, 0, h->cd, e->cd_frames, h->cd_n, e->cd_off + h->cd_n * 4, 0);
			}
		}
		return;
	}
	if (q != p) {
		a = alt_take(q);
		if (a && a->pcm && a->frames)
			start_voice(is_test, ch, p, q, 2, a->pcm, a->frames, a->frames, 0, 1);
	}
}

/* Key-off hook (sound thread, inside ymz_run at write's chip time; FIX6 point 1). ch == -1: all test-chip voices
 * (test_reset / YMZT_RESET). IKUZE key-offs do not call this (the chip keeps playing, so the host voice keeps playing). */
static void keyoff_hook(int is_test, int ch)
{
	int i;

	for (i = 0; i < CDV_VOICES; i++)
		if (vv[i].on && vv[i].is_test == (uint8_t)is_test && (ch < 0 || vv[i].ch == (uint8_t)ch))
			voice_stop(&vv[i]);
}

/* ---- mixing ------------------------------------------------------------------------------------------------------ */

static void mix_voice_441(struct voice *v, int16_t *lr, int n, int start_i)
{
	int i;
	const unsigned slot = (unsigned)(v - vv);

	for (i = start_i; i < n; i++) {
		float sl = 0.0f, sr = 0.0f, g;
		const float *c;
		int k;
		int64_t b, b_end;

		if (!v->on)
			return;
		if (m_taken + i < v->start_m)
			continue;
		if (v->v >= v->frames) { /* FIX6 point 6: play to clip end; taps past end read as 0 */
			voice_stop(v);
			return;
		}
		c = ps2m_rs_coef[v->acc / (48000 / PS2M_RS_PH)];
		b = (int64_t)v->v - PS2M_RS_HALF;
		b_end = b + PS2M_RS_TAPS - 1;
		if (v->gen == 0 || b_end < (int64_t)v->head_n) {
			/* fully in head (or no tail): plain loop, sample-identical to before */
			for (k = 0; k < PS2M_RS_TAPS; k++) {
				const int64_t j = b + k;
				if (j >= 0 && j < (int64_t)v->frames) {
					const int16_t *x = v->pcm + (size_t)j * 2;
					sl += (float)x[0] * c[k];
					sr += (float)x[1] * c[k];
				}
			}
		} else if (b >= (int64_t)v->head_n) {
			/* fully in tail region */
			if (__atomic_load_n(&slot_ready[slot], __ATOMIC_ACQUIRE) != v->gen) {
				__atomic_fetch_add(&st_late, 1, __ATOMIC_RELAXED);
				lr_push(LR_LATE, v->phrase, 0, 0, 0, 0, 0, (uint32_t)frame_count);
				voice_stop(v);
				return;
			}
			{
				const int16_t *tail = m_tail[slot] - (size_t)v->head_n * 2;
				for (k = 0; k < PS2M_RS_TAPS; k++) {
					const int64_t j = b + k;
					if (j >= 0 && j < (int64_t)v->frames) {
						const int16_t *x = tail + (size_t)j * 2;
						sl += (float)x[0] * c[k];
						sr += (float)x[1] * c[k];
					}
				}
			}
		} else {
			/* boundary window: needs tail if any tap is in [head_n, frames) */
			if (b_end >= (int64_t)v->head_n && b < (int64_t)v->frames &&
			    __atomic_load_n(&slot_ready[slot], __ATOMIC_ACQUIRE) != v->gen) {
				__atomic_fetch_add(&st_late, 1, __ATOMIC_RELAXED);
				lr_push(LR_LATE, v->phrase, 0, 0, 0, 0, 0, (uint32_t)frame_count);
				voice_stop(v);
				return;
			}
			{
				const int16_t *tail = m_tail[slot] - (size_t)v->head_n * 2;
				for (k = 0; k < PS2M_RS_TAPS; k++) {
					const int64_t j = b + k;
					if (j >= 0 && j < (int64_t)v->frames) {
						const int16_t *x = (j < (int64_t)v->head_n) ? (v->pcm + (size_t)j * 2) : (tail + (size_t)j * 2);
						sl += (float)x[0] * c[k];
						sr += (float)x[1] * c[k];
					}
				}
			}
		}
		g = voice_gain(v);
		if (!v->g_init) { v->g = g; v->g_init = 1; }
		else v->g += (g - v->g) * (1.0f / 256.0f);
		lr[2 * i] = sat16(lr[2 * i] + (int32_t)(sl * v->g));
		lr[2 * i + 1] = sat16(lr[2 * i + 1] + (int32_t)(sr * v->g));
		v->acc += 44100;
		if (v->acc >= 48000) {
			v->acc -= 48000;
			v->v++;
		}
	}
}

static void mix_voice_16(struct voice *v, int16_t *lr, int n, int start_i)
{
	/* 16 kHz -> 48 kHz exactly 1:3, 32-tap Kaiser-windowed sinc, cutoff 0.45 of 16 kHz (FIX6 point 5). */
	int i;

	for (i = start_i; i < n; i++) {
		float s = 0.0f, g;
		const float *c;
		int k;
		int64_t b;

		if (!v->on)
			return;
		if (m_taken + i < v->start_m)
			continue;
		if (v->v >= v->frames) {
			voice_stop(v);
			return;
		}
		c = k16[v->acc];
		b = (int64_t)v->v - ALT_HALF;
		for (k = 0; k < ALT_TAPS; k++) {
			const int64_t j = b + k;
			if (j >= 0 && j < (int64_t)v->frames)
				s += (float)v->pcm[j] * c[k];
		}
		g = voice_gain(v);
		if (!v->g_init) { v->g = g; v->g_init = 1; }
		else v->g += (g - v->g) * (1.0f / 256.0f);
		/* Mono chip: same gain to both output channels; clip's own L/R would be per-channel, but 16k take is mono. */
		lr[2 * i] = sat16(lr[2 * i] + (int32_t)(s * v->g));
		lr[2 * i + 1] = sat16(lr[2 * i + 1] + (int32_t)(s * v->g));
		v->acc++;
		if (v->acc >= 3) {
			v->acc = 0;
			v->v++;
		}
	}
}



void cdvoice_mix(int16_t *lr, int n)
{
	int i;

	if (cut_req != cut_seen) {
		cut_seen = cut_req;
		cdvoice_clear();
	}
	for (i = 0; i < CDV_VOICES; i++) {
		struct voice *v = &vv[i];
		if (!v->on)
			continue;
		if (v->src16)
			mix_voice_16(v, lr, n, 0);
		else
			mix_voice_441(v, lr, n, 0);
	}
	m_taken += n;
}

void cdvoice_skip(int n)
{
	int i;

	m_taken += n;
	for (i = 0; i < CDV_VOICES; i++) {
		struct voice *v = &vv[i];
		uint32_t adv;
		if (!v->on)
			continue;
		if (m_taken <= v->start_m)
			continue;
		/* advance source by frames consumed in this skipped interval - approximate: n frames at 48k */
		if (v->src16) {
			uint64_t out = n;
			uint32_t src = (uint32_t)(out / 3);
			v->acc += (uint32_t)(out % 3);
			if (v->acc >= 3) { v->acc -= 3; src++; }
			v->v += src;
		} else {
			uint64_t acc = (uint64_t)v->acc + (uint64_t)n * 44100;
			v->v += (uint32_t)(acc / 48000);
			v->acc = (uint32_t)(acc % 48000);
		}
		if (v->v >= v->frames) /* FIX6 point 6 */
			voice_stop(v);
	}
}

static double bessel_i0(double x)
{
	double s = 1, t = 1;
	int k;

	for (k = 1; k < 40; k++) {
		t *= (x / (2 * k)) * (x / (2 * k));
		s += t;
	}
	return s;
}

static void alt_rs_init(void)
{
	static int done;
	const double fc = 0.45, beta = 8.0;
	int ph, k;

	if (done)
		return;
	for (ph = 0; ph < 3; ph++) {
		double frac = (double)ph / 3.0, w[ALT_TAPS], sum = 0;
		for (k = 0; k < ALT_TAPS; k++) {
			double x = (double)(k - (ALT_TAPS / 2 - 1)) - frac;
			double s = x == 0 ? 2 * fc : sin(2 * M_PI * fc * x) / (M_PI * x);
			double r = x / (ALT_TAPS / 2);
			double win = r * r < 1 ? bessel_i0(beta * sqrt(1 - r * r)) / bessel_i0(beta) : 0;
			w[k] = s * win;
			sum += w[k];
		}
		for (k = 0; k < ALT_TAPS; k++)
			k16[ph][k] = (float)(w[k] / sum);
	}
	done = 1;
}

void cdvoice_attach(uint64_t step)
{
	out_step = step;
	m_taken = 0;
	cut_req = cut_seen = 0;
	alt_rs_init();
	cdvoice_clear();
	ymz_keyon_hook = keyon_hook;
	ymz_keyoff_hook = keyoff_hook;
	__sync_synchronize();
	m_rom_ready = 1;
}

/* ---- reader thread: load file, decode alt takes ------------------------------------------------------------------ */

static uint32_t be32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int file_read_all(HANDLE fh, void *dst, uint32_t n, uint64_t off)
{
	IO_STATUS_BLOCK io;
	uint8_t *p = (uint8_t *)dst;
	uint32_t left = n;

	while (left) {
		uint32_t chunk = left > 0x10000 ? 0x10000 : left;
		io.information = 0;
		if (!NT_SUCCESS(NtReadFile(fh, 0, NULL, NULL, &io, p, chunk, &off)) || io.information == 0)
			return -1;
		p += io.information;
		off += io.information;
		left -= (uint32_t)io.information;
	}
	return 0;
}

static void mem_report(const char *when, uint32_t extra)
{
	MM_QUERY_STATISTICS_RESULT ms;
	memset(&ms, 0, sizeof(ms));
	ms.size = sizeof(ms);
	MmQueryStatistics(&ms);
	log_printf(C_WHITE, "CD VOICES: %s: %u MB FREE, %u BYTES %s", when,
	           (unsigned)(ms.title.available_pages / 256), (unsigned)extra,
	           extra ? "FOR CDVOICE" : "IN USE");
}

static uint32_t reader_main(void *u)
{
	char kp[260];
	ANSI_STRING name;
	OBJECT_ATTRIBUTES at;
	IO_STATUS_BLOCK io;
	HANDLE fh;
	uint8_t hdr[CDV_HDR];
	uint32_t data_off = 0, i;
	uint64_t t0, t1;
	unsigned swap_ms = 0;
	MM_QUERY_STATISTICS_RESULT ms0, ms1;

	(void)u;
	memset(&ms0, 0, sizeof(ms0));
	ms0.size = sizeof(ms0);
	MmQueryStatistics(&ms0);

	if (launch_path(kp, sizeof(kp), "cdvoice.bin")) {
		snprintf(m_why, sizeof(m_why), "NO CDVOICE.BIN (NO PATH)");
		m_state = CDV_MISSING;
		log_printf(C_YELLOW, "CD VOICES: %s: VOICES STAY ARCADE", m_why);
		goto done_alt;
	}
	for (i = 0; kp[i]; i++)
		if (kp[i] == '/')
			kp[i] = '\\';
	name.length = (uint16_t)strlen(kp);
	name.maximum_length = (uint16_t)(name.length + 1);
	name.pointer = kp;
	at.root_directory = kp[0] == '\\' ? 0 : OB_DOS_DEVICES;
	at.name = &name;
	at.attributes = 0;
	if (!NT_SUCCESS(NtCreateFile(&fh, GENERIC_READ | SYNCHRONIZE, &at, &io, NULL, FILE_ATTRIBUTE_NORMAL,
	                             FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE))) {
		snprintf(m_why, sizeof(m_why), "NO CDVOICE.BIN BESIDE THE XEX FILES");
		m_state = CDV_MISSING;
		log_printf(C_YELLOW, "CD VOICES: NO CDVOICE.BIN: VOICES STAY ARCADE");
		goto done_alt;
	}
	if (file_read_all(fh, hdr, CDV_HDR, 0) || memcmp(hdr, CDV_MAGIC, 4) != 0 || le32(hdr + 4) != CDV_VER ||
	    le32(hdr + 8) != CDV_RATE || le32(hdr + 12) != CDV_CH || le32(hdr + 16) != CDV_FIRST || le32(hdr + 20) != CDV_COUNT) {
		NtClose(fh);
		snprintf(m_why, sizeof(m_why), "CDVOICE.BIN IS NOT RIGHT");
		m_state = CDV_BAD;
		log_printf(C_RED, "CD VOICES: BAD HEADER: VOICES STAY ARCADE");
		goto done_alt;
	}
	{
		uint32_t fb = le32(hdr + 28);
		data_off = le32(hdr + 24);
		if ((data_off & 1) || fb < data_off || data_off < CDV_HDR + CDV_COUNT * CDV_ENT || fb > 64u * 1024u * 1024u) {
			NtClose(fh);
			snprintf(m_why, sizeof(m_why), "CDVOICE.BIN IS NOT RIGHT");
			m_state = CDV_BAD;
			log_printf(C_RED, "CD VOICES: BAD SIZE: VOICES STAY ARCADE");
			goto done_alt;
		}
		m_file_bytes = fb;
	}
	{
		uint8_t tab[CDV_COUNT * CDV_ENT];
		uint32_t head_total = 0, tail_max = 0, clips = 0;
		uint8_t *heads = NULL;
		int16_t *tails = NULL;

		if (file_read_all(fh, tab, sizeof(tab), CDV_HDR)) {
			NtClose(fh);
			snprintf(m_why, sizeof(m_why), "CDVOICE.BIN NOT READABLE");
			m_state = CDV_BAD;
			log_printf(C_RED, "CD VOICES: TABLE READ FAILED");
			goto done_alt;
		}
		for (i = 0; i < CDV_COUNT; i++) {
			const uint8_t *e = tab + i * CDV_ENT;
			struct cdv_ent *d = &m_ent[i];
			d->cd_off = le32(e + 0);
			d->cd_frames = le32(e + 4);
			d->match_off = le32(e + 8);
			d->match_frames = le32(e + 12);
			if ((d->cd_off && ((d->cd_off & 3) || (uint64_t)d->cd_off + (uint64_t)d->cd_frames * 4 > m_file_bytes)) ||
			    (d->match_off && ((d->match_off & 3) || (uint64_t)d->match_off + (uint64_t)d->match_frames * 4 > m_file_bytes))) {
				NtClose(fh);
				snprintf(m_why, sizeof(m_why), "CDVOICE.BIN IS NOT RIGHT");
				m_state = CDV_BAD;
				log_printf(C_RED, "CD VOICES: ENTRY %u OUT OF RANGE", (unsigned)i);
				goto done_alt;
			}
			m_head[i].cd = m_head[i].match = NULL;
			m_head[i].cd_n = m_head[i].match_n = 0;
			if (d->cd_off && d->cd_frames) {
				uint32_t hn = d->cd_frames < CDV_HEAD_FRAMES ? d->cd_frames : CDV_HEAD_FRAMES;
				m_head[i].cd_n = hn;
				head_total += hn * 4;
				if (d->cd_frames - hn > tail_max)
					tail_max = d->cd_frames - hn;
				clips++;
			}
			if (d->match_off && d->match_frames) {
				uint32_t hn = d->match_frames < CDV_HEAD_FRAMES ? d->match_frames : CDV_HEAD_FRAMES;
				m_head[i].match_n = hn;
				head_total += hn * 4;
				if (d->match_frames - hn > tail_max)
					tail_max = d->match_frames - hn;
				clips++;
			}
		}
		if (head_total)
			heads = (uint8_t *)malloc(head_total);
		if (tail_max)
			tails = (int16_t *)malloc((size_t)CDV_VOICES * tail_max * 4);
		if ((head_total && !heads) || (tail_max && !tails)) {
			free(heads);
			free(tails);
			NtClose(fh);
			snprintf(m_why, sizeof(m_why), "NO MEMORY FOR CDVOICE.BIN");
			m_state = CDV_BAD;
			log_printf(C_RED, "CD VOICES: NO MEMORY FOR CDVOICE.BIN");
			goto done_alt;
		}
		t0 = tb_read();
		{
			uint32_t pos = 0;
			for (i = 0; i < CDV_COUNT; i++) {
				struct cdv_ent *d = &m_ent[i];
				uint32_t j, n16;
				if (d->cd_off && d->cd_frames) {
					uint32_t bytes = m_head[i].cd_n * 4;
					uint16_t *w;
					if (file_read_all(fh, heads + pos, bytes, d->cd_off)) {
						free(heads);
						free(tails);
						NtClose(fh);
						snprintf(m_why, sizeof(m_why), "CDVOICE.BIN NOT READABLE");
						m_state = CDV_BAD;
						log_printf(C_RED, "CD VOICES: HEAD READ FAILED");
						goto done_alt;
					}
					w = (uint16_t *)(heads + pos);
					n16 = bytes / 2;
					for (j = 0; j < n16; j++)
						w[j] = (uint16_t)((w[j] >> 8) | (w[j] << 8));
					m_head[i].cd = (const int16_t *)w;
					pos += bytes;
				}
				if (d->match_off && d->match_frames) {
					uint32_t bytes = m_head[i].match_n * 4;
					uint16_t *w;
					if (file_read_all(fh, heads + pos, bytes, d->match_off)) {
						free(heads);
						free(tails);
						NtClose(fh);
						snprintf(m_why, sizeof(m_why), "CDVOICE.BIN NOT READABLE");
						m_state = CDV_BAD;
						log_printf(C_RED, "CD VOICES: HEAD READ FAILED");
						goto done_alt;
					}
					w = (uint16_t *)(heads + pos);
					n16 = bytes / 2;
					for (j = 0; j < n16; j++)
						w[j] = (uint16_t)((w[j] >> 8) | (w[j] << 8));
					m_head[i].match = (const int16_t *)w;
					pos += bytes;
				}
			}
		}
		t1 = tb_read();
		swap_ms = tb_us(t0, t1) / 1000;
		for (i = 0; i < CDV_VOICES; i++)
			m_tail[i] = tails ? tails + (size_t)i * tail_max * 2 : NULL;
		m_fh = fh; /* keep open for tail reads */
		memset(&ms1, 0, sizeof(ms1));
		ms1.size = sizeof(ms1);
		MmQueryStatistics(&ms1);
		log_printf(C_GREEN,
		           "CD VOICES: CDVOICE.BIN OK: %u BYTES ON DISK, %u PHRASES, %u CLIPS, HEADS %u KB (0.5 S), TAILS %u x %u KB, %u MB FREE BEFORE, %u MB FREE AFTER, READ + SWAP IN %u MS",
		           (unsigned)m_file_bytes, (unsigned)CDV_COUNT, (unsigned)clips,
		           (unsigned)(head_total / 1024), (unsigned)CDV_VOICES, (unsigned)(tail_max * 4 / 1024),
		           (unsigned)(ms0.title.available_pages / 256), (unsigned)(ms1.title.available_pages / 256),
		           swap_ms);
		m_why[0] = 0;
		__sync_synchronize();
		m_state = CDV_OK;
	}

done_alt:
	/* decode arcade alternate takes 160-164 once (16 kHz mono) with ymz_decode_phrase, like host/pc/main.c -phrases */
	{
		uint32_t alt_bytes = 0;
		int k;
		log_printf(C_WHITE, "CD VOICES: ALT TAKES WAIT FOR THE SOUND ROM");
		while (!m_rom_ready)
			xsdk_thread_sleep(50);
		__sync_synchronize();
		for (k = 0; k < CDV_ALT_N; k++) {
			const int ph = alt_map[k].q;
			int rate = 16000, n;
			int16_t *buf = (int16_t *)malloc(512 * 1024 * sizeof(int16_t)); /* generous */
			if (!buf) {
				log_printf(C_RED, "CD VOICES: NO MEMORY FOR ALT PHRASE %d", ph);
				continue;
			}
			n = ymz_decode_phrase(ph, buf, 512 * 1024, &rate);
			if (n > 0) {
				int16_t *tight = (int16_t *)realloc(buf, (size_t)n * sizeof(int16_t));
				m_alt_take[k].pcm = tight ? tight : buf;
				m_alt_take[k].frames = (uint32_t)n;
				__sync_synchronize();
				m_alt_take[k].phrase = ph;
				alt_bytes += (uint32_t)n * 2;
			} else {
				free(buf);
				log_printf(C_YELLOW, "CD VOICES: ALT PHRASE %d DECODED EMPTY", ph);
			}
		}
		log_printf(C_WHITE, "CD VOICES: ALT TAKES DECODED: %u BYTES FOR %d PHRASES", (unsigned)alt_bytes, CDV_ALT_N);
	}
	if (m_state == CDV_OK) {
		uint64_t last_read = tb_read();
		uint32_t keep_at = 0;
		static uint8_t keep_buf[4096];
		for (;;) {
			const unsigned r = __atomic_load_n(&rq_r, __ATOMIC_ACQUIRE);
			const unsigned w = __atomic_load_n(&rq_w, __ATOMIC_ACQUIRE);
			if (r != w) {
				const struct tail_rq req = rq[r & (CDV_RQ - 1)];
				__atomic_store_n(&rq_r, r + 1, __ATOMIC_RELEASE);
				if (__atomic_load_n(&slot_want[req.slot], __ATOMIC_ACQUIRE) == req.gen) {
					const uint64_t t0r = tb_read();
					unsigned us;
					uint32_t bytes = req.frames * 4;
					__atomic_store_n(&slot_ready[req.slot], 0, __ATOMIC_RELEASE);
					__sync_synchronize();
					if (file_read_all(m_fh, m_tail[req.slot], bytes, req.off)) {
						__atomic_fetch_add(&st_rd_fail, 1, __ATOMIC_RELAXED);
					} else {
						uint16_t *sw = (uint16_t *)m_tail[req.slot];
						uint32_t n16 = bytes / 2, j;
						for (j = 0; j < n16; j++)
							sw[j] = (uint16_t)((sw[j] >> 8) | (sw[j] << 8));
						__sync_synchronize();
						if (__atomic_load_n(&slot_want[req.slot], __ATOMIC_ACQUIRE) == req.gen)
							__atomic_store_n(&slot_ready[req.slot], req.gen, __ATOMIC_RELEASE);
					}
					us = tb_us(t0r, tb_read());
					last_read = tb_read();
					__atomic_fetch_add(&st_tails, 1, __ATOMIC_RELAXED);
					{
						uint32_t prev;
						do {
							prev = __atomic_load_n(&st_max_us, __ATOMIC_RELAXED);
							if (us <= prev)
								break;
						} while (!__atomic_compare_exchange_n(&st_max_us, &prev, us, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED));
					}
					if (us > 150000u) {
						__atomic_store_n(&st_slow_kb, bytes / 1024, __ATOMIC_RELAXED);
						__atomic_store_n(&st_slow_us, us, __ATOMIC_RELEASE);
						__atomic_fetch_add(&st_slow_w, 1, __ATOMIC_RELEASE);
					}
				}
				continue;
			}
			if (tb_us(last_read, tb_read()) >= 3000000u && m_file_bytes > 4096) {
				keep_at = (keep_at + (1u << 20) + 4096) % (m_file_bytes - 4096);
				if (file_read_all(m_fh, keep_buf, sizeof(keep_buf), keep_at & ~4095u) == 0)
					__atomic_fetch_add(&st_keep, 1, __ATOMIC_RELAXED);
				last_read = tb_read();
			}
			xsdk_thread_sleep(1);
		}
	}
	return 0;
}

/* ---- public ------------------------------------------------------------------------------------------------------ */

void cdvoice_init(void)
{
	HANDLE h;

	m_state = CDV_CHECKING;
	snprintf(m_why, sizeof(m_why), "LOADING CDVOICE.BIN");
	if (!NT_SUCCESS(xsdk_thread_create_on(&h, 64 * 1024, reader_main, NULL, CDV_THREAD))) {
		m_state = CDV_BAD;
		snprintf(m_why, sizeof(m_why), "NO READER THREAD");
		log_printf(C_RED, "CD VOICES: READER THREAD DID NOT START");
		return;
	}
	NtClose(h);
}

int cdvoice_state(void) { return m_state; }
const char *cdvoice_why(void) { return m_state == CDV_OK ? "" : m_why; }
void cdvoice_set_voices(int cd) { m_voices_cd = cd != 0; }
void cdvoice_set_match(int cd) { m_match_cd = cd != 0; }
void cdvoice_set_alt(int on) { m_alt = on != 0; }
int cdvoice_active(void) { return m_voices_cd && m_state == CDV_OK; }

void cdvoice_vblank(void)
{
	static unsigned calls, last_tails;
	const int log_on = cfg.netlog || cfg.framelog; /* spec: only while the network/frame log is on */

	while (lr_r != __atomic_load_n(&lr_w, __ATOMIC_ACQUIRE)) {
		const struct lrec r = lrq[lr_r & (CDV_LRQ - 1)];
		__atomic_store_n(&lr_r, lr_r + 1, __ATOMIC_RELEASE);
		if (r.type == LR_START) {
			if (log_on)
				log_printf(C_WHITE, "CD VOICE: PHRASE %u -> %u%s VAR %s CHIP %s CH %u (EMU %u)",
				           (unsigned)r.phrase, (unsigned)r.q, r.alt ? " ALT" : "",
				           r.variant == 1 ? "CD" : r.variant == 0 ? "MATCH" : "ARCADE",
				           r.is_test ? "ZT" : "ZM", (unsigned)r.ch, (unsigned)r.f);
		} else if (r.type == LR_LATE) {
			log_printf(C_YELLOW, "CD VOICES: PHRASE %u CUT: ITS TAIL WAS NOT READ IN TIME (EMU %u)",
			           (unsigned)r.phrase, (unsigned)r.f);
		}
	}
	if (lr_lost) {
		if (log_on)
			log_printf(C_YELLOW, "CD VOICES: %u LOG RECORDS LOST", lr_lost);
		lr_lost = 0;
	}
	{
		const unsigned sw = __atomic_load_n(&st_slow_w, __ATOMIC_ACQUIRE);
		if (sw != st_slow_seen) {
			const uint32_t us = __atomic_load_n(&st_slow_us, __ATOMIC_RELAXED);
			const uint32_t kb = __atomic_load_n(&st_slow_kb, __ATOMIC_RELAXED);
			st_slow_seen = sw;
			log_printf(C_YELLOW, "CD VOICES: A TAIL READ TOOK %u MS (PHRASE CLIP %u KB)",
			           (unsigned)(us / 1000), (unsigned)kb);
		}
	}
	if (++calls >= 3600) {
		const unsigned tails = __atomic_load_n(&st_tails, __ATOMIC_RELAXED);
		calls = 0;
		if (tails != last_tails) {
			last_tails = tails;
			log_printf(C_WHITE, "CD VOICES: %u TAILS READ, LONGEST %u MS, %u CUT, %u FAILED, %u LOST, %u KEEP-AWAKE",
			           (unsigned)tails,
			           (unsigned)(__atomic_load_n(&st_max_us, __ATOMIC_RELAXED) / 1000),
			           (unsigned)__atomic_load_n(&st_late, __ATOMIC_RELAXED),
			           (unsigned)__atomic_load_n(&st_rd_fail, __ATOMIC_RELAXED),
			           (unsigned)__atomic_load_n(&st_rq_lost, __ATOMIC_RELAXED),
			           (unsigned)__atomic_load_n(&st_keep, __ATOMIC_RELAXED));
		}
	}
}
