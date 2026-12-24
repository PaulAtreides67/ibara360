/* Test 160 (CD VOICES, work/cdvoice/SPEC2.md). See cdvoice.h. */
/* test 172: whole-file version restored from 7bef22b (the test 170/171 streamed heads + tails are dropped). */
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

static uint8_t *m_file;             /* whole cdvoice.bin */
static uint32_t m_file_bytes;
static struct cdv_ent m_ent[CDV_COUNT];
static struct cdv_alt m_alt_take[CDV_ALT_N];

/* ---- the sound thread: host voices ------------------------------------------------------------------------------- */

struct voice {
	uint8_t on, is_test, ch;
	uint8_t cat, att;              /* latched at key-on (chip_sample: (ga&&att==1 ? ga : g)[cat]) */
	uint8_t phrase;                /* keyed phrase p: ymz_phrase_k[p] latched at key-on (see gk), not read live */
	uint16_t gk;                   /* factor taken at key-on; 0 once ymz_phrase_k[phrase] reads 0 (as the chip's c->gk with
	                                * ymz_hush_keyed), never back up for this key-on (test 195) */
	uint8_t vol2, pan;             /* current (followed live) */
	uint8_t src16;                 /* 1 = 16 kHz arcade take (1:3 polyphase), 0 = 44.1 kHz CD clip (sinc) */
	uint8_t g_init;                /* 0 until the first mixed output sample snaps v->g to the gain (no attack ramp) */
	const int16_t *pcm;            /* interleaved stereo for CD, mono for arcade */
	uint32_t frames;               /* source frames */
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
static int16_t k16_q14[3][ALT_TAPS]; /* test 173: the same taps x 16384 rounded (integer sums in mix_voice_16) */

/* log records (sound thread -> game thread) */
enum { LR_BOOT, LR_START };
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
		__atomic_fetch_add(&lr_lost, 1, __ATOMIC_RELAXED);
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
 * cat/att latched at key-on (spec); gk = ymz_phrase_k[keyed phrase p] latched at key-on, 0 for good once hushed
 * (test 195), so ymz_hush_keyed/attract hush (factor 0) silences host voices like the chip. board voices take the chip's ramped gain (test 164: faded out while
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
	if (!ymz_phrase_k[v->phrase])
		v->gk = 0; /* test 195: a hush sticks for this key-on (the chip: ymz_hush_keyed) */
	gk = v->gk;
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

static void start_voice(int is_test, int ch, int phrase, int q, int variant, const int16_t *pcm, uint32_t frames, int src16)
{
	struct voice *v;
	u8 vol2 = 0, pan = 64, cat = 0, att = 0, mute = 0, vlma = 0, bsl = 0;
	uint64_t t;

	if (!pcm || !frames)
		return;
	/* sndout.c: "Output lags the chip by 16 input samples"; start at key-on chip time + 16 chip samples (FIX6 point 4). */
	t = ymz_chip_time() + 16ULL * CPU_HZ / ymz_rate();
	ymz_voice_hush(is_test, ch); /* output only: voice_hush, applied at block start; chip state untouched */
	ymz_voice_info(is_test, ch, &vol2, &pan, &cat, &att, &mute, &vlma, &bsl);
	v = voice_alloc(is_test, ch);
	v->on = 1;
	v->is_test = (uint8_t)is_test;
	v->ch = (uint8_t)ch;
	v->cat = ymz_phrase_cat[phrase & 0xFF]; /* chip sets c->cat at block start, after this hook: latch the new phrase's */
	v->att = att;                            /* chip sets c->att in the key-on branch before the hook: already the new one */
	v->phrase = (uint8_t)phrase; /* keyed phrase p, for ymz_phrase_k[p] at key-on (gk) */
	v->gk = ymz_phrase_k[phrase & 0xFF];
	v->vol2 = vol2;
	v->pan = pan;
	v->src16 = (uint8_t)src16;
	v->pcm = pcm;
	v->frames = frames;
	v->v = 0;
	v->acc = 0;
	v->start_m = (t * 65536 + out_step - 1) / out_step; /* exact output sample, like ps2music ev_push */
	v->g = 0.0f;
	v->g_init = 0; /* first mixed sample snaps to gain (no fade-in); 1/256 smoothing after that */
	lr_push(LR_START, phrase, q, variant, is_test, ch, q != phrase, (uint32_t)frame_count);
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

/* Key-on hook (sound thread, inside ymz_run at write's chip time). Decides whether to replace this key-on. */
static void keyon_hook(int is_test, int ch, u8 phrase)
{
	const int p = phrase;
	int q = p;
	const struct cdv_ent *e;
	const struct cdv_alt *a;

	keyoff_hook(is_test, ch); /* test 199: a new key-on ends this channel's host voice, also when it is not replaced */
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
		e = &m_ent[q - CDV_FIRST];
		if (use_cd) {
			if (e->cd_off && e->cd_frames)
				start_voice(is_test, ch, p, q, 1, (const int16_t *)(m_file + e->cd_off), e->cd_frames, 0);
		} else {
			const uint32_t off = e->match_off ? e->match_off : e->cd_off;
			const uint32_t fr = e->match_off ? e->match_frames : e->cd_frames;
			if (off && fr)
				start_voice(is_test, ch, p, q, e->match_off ? 0 : 1, (const int16_t *)(m_file + off), fr, 0);
		}
		return;
	}
	if (q != p) {
		a = alt_take(q);
		if (a && a->pcm && a->frames)
			start_voice(is_test, ch, p, q, 2, a->pcm, a->frames, 1);
	}
}

/* ---- mixing ------------------------------------------------------------------------------------------------------ */

static void mix_voice_441(struct voice *v, int16_t *lr, int n, int start_i)
{
	int i;

	for (i = start_i; i < n; i++) {
		float sl = 0.0f, sr = 0.0f, g;
		int32_t al = 0, ar = 0; /* test 173: integer taps (Q14), one float conversion at the end */
		const int16_t *cq;
		int k;
		int64_t b;

		if (!v->on)
			return;
		if (m_taken + i < v->start_m)
			continue;
		if (v->v >= v->frames) { /* FIX6 point 6: play to clip end; taps past end read as 0 */
			voice_stop(v);
			return;
		}
		cq = ps2m_rs_q14[v->acc / (48000 / PS2M_RS_PH)];
		b = (int64_t)v->v - PS2M_RS_HALF;
		for (k = 0; k < PS2M_RS_TAPS; k++) {
			const int64_t j = b + k;
			if (j >= 0 && j < (int64_t)v->frames) {
				const int16_t *x = v->pcm + (size_t)j * 2;
				al += (int32_t)x[0] * cq[k];
				ar += (int32_t)x[1] * cq[k];
			}
		}
		sl = (float)al * (1.0f / 16384.0f);
		sr = (float)ar * (1.0f / 16384.0f);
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
		int32_t a = 0; /* test 173: integer taps (Q14) */
		const int16_t *cq;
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
		cq = k16_q14[v->acc];
		b = (int64_t)v->v - ALT_HALF;
		for (k = 0; k < ALT_TAPS; k++) {
			const int64_t j = b + k;
			if (j >= 0 && j < (int64_t)v->frames)
				a += (int32_t)v->pcm[j] * cq[k];
		}
		s = (float)a * (1.0f / 16384.0f);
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
	const uint64_t from = m_taken;
	int i;

	m_taken += n;
	for (i = 0; i < CDV_VOICES; i++) {
		struct voice *v = &vv[i];
		uint32_t d;
		if (!v->on)
			continue;
		if (m_taken <= v->start_m)
			continue;
		d = (uint32_t)(m_taken - (v->start_m > from ? v->start_m : from)); /* test 199: its own frames of the n */
		if (v->src16) {
			uint64_t out = d;
			uint32_t src = (uint32_t)(out / 3);
			v->acc += (uint32_t)(out % 3);
			if (v->acc >= 3) { v->acc -= 3; src++; }
			v->v += src;
		} else {
			uint64_t acc = (uint64_t)v->acc + (uint64_t)d * 44100;
			v->v += (uint32_t)(acc / 48000);
			v->acc = (uint32_t)(acc % 48000);
		}
		if (v->v >= v->frames) /* FIX6 point 6 */
			voice_stop(v);
	}
}

/* test 199: 1 = a clip there is (off != 0) that is not whole 16-bit samples inside the file's data */
static int clip_bad(uint32_t off, uint32_t frames, uint32_t data_off)
{
	return off && ((off & 1) || off < data_off || (uint64_t)off + (uint64_t)frames * 4 > m_file_bytes);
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
		for (k = 0; k < ALT_TAPS; k++) {
			const double x = w[k] / sum * 16384.0; /* test 173: round half away from zero */
			k16[ph][k] = (float)(w[k] / sum);
			k16_q14[ph][k] = (int16_t)(x >= 0 ? (int)(x + 0.5) : -(int)(-x + 0.5));
		}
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
	m_file = (uint8_t *)malloc(m_file_bytes);
	if (!m_file) {
		NtClose(fh);
		snprintf(m_why, sizeof(m_why), "NO MEMORY FOR CDVOICE.BIN");
		m_state = CDV_BAD;
		log_printf(C_RED, "CD VOICES: NO MEMORY FOR %u BYTES", (unsigned)m_file_bytes);
		goto done_alt;
	}
	if (file_read_all(fh, m_file, m_file_bytes, 0)) {
		NtClose(fh);
		free(m_file);
		m_file = NULL;
		snprintf(m_why, sizeof(m_why), "CDVOICE.BIN NOT READABLE");
		m_state = CDV_BAD;
		log_printf(C_RED, "CD VOICES: READ FAILED");
		goto done_alt;
	}
	NtClose(fh);
	for (i = 0; i < CDV_COUNT; i++) {
		const uint8_t *e = m_file + CDV_HDR + i * CDV_ENT;
		struct cdv_ent *d = &m_ent[i];
		d->cd_off = le32(e + 0);
		d->cd_frames = le32(e + 4);
		d->match_off = le32(e + 8);
		d->match_frames = le32(e + 12);
		if (clip_bad(d->cd_off, d->cd_frames, data_off) || clip_bad(d->match_off, d->match_frames, data_off)) {
			free(m_file);
			m_file = NULL;
			snprintf(m_why, sizeof(m_why), "CDVOICE.BIN IS NOT RIGHT");
			m_state = CDV_BAD;
			log_printf(C_RED, "CD VOICES: ENTRY %u OUT OF RANGE", (unsigned)i);
			goto done_alt;
		}
	}
	t0 = tb_read();
	{
		uint16_t *w = (uint16_t *)(m_file + data_off);
		uint32_t n = (m_file_bytes - data_off) / 2, j;
		for (j = 0; j < n; j++)
			w[j] = (uint16_t)((w[j] >> 8) | (w[j] << 8));
	}
	t1 = tb_read();
	swap_ms = tb_us(t0, t1) / 1000;
	memset(&ms1, 0, sizeof(ms1));
	ms1.size = sizeof(ms1);
	MmQueryStatistics(&ms1);
	log_printf(C_GREEN, "CD VOICES: CDVOICE.BIN OK: %u BYTES, %u PHRASES, %u MB FREE BEFORE, %u MB FREE AFTER, PCM SWAPPED TO BIG-ENDIAN IN %u MS",
	           (unsigned)m_file_bytes, (unsigned)CDV_COUNT,
	           (unsigned)(ms0.title.available_pages / 256), (unsigned)(ms1.title.available_pages / 256),
	           swap_ms);
	m_why[0] = 0;
	__sync_synchronize();
	m_state = CDV_OK;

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
	const int log_on = cfg.netlog || cfg.framelog; /* spec: only while the network/frame log is on */

	while (lr_r != __atomic_load_n(&lr_w, __ATOMIC_ACQUIRE)) {
		const struct lrec r = lrq[lr_r & (CDV_LRQ - 1)];
		__atomic_store_n(&lr_r, lr_r + 1, __ATOMIC_RELEASE);
		if (log_on && r.type == LR_START)
			log_printf(C_WHITE, "CD VOICE: PHRASE %u -> %u%s VAR %s CHIP %s CH %u (EMU %u)",
			           (unsigned)r.phrase, (unsigned)r.q, r.alt ? " ALT" : "",
			           r.variant == 1 ? "CD" : r.variant == 0 ? "MATCH" : "ARCADE",
			           r.is_test ? "ZT" : "ZM", (unsigned)r.ch, (unsigned)r.f);
	}
	{
		const unsigned lost = __atomic_exchange_n(&lr_lost, 0, __ATOMIC_RELAXED); /* test 199: the sound thread adds */
		if (lost && log_on)
			log_printf(C_YELLOW, "CD VOICES: %u LOG RECORDS LOST", lost);
	}
}
