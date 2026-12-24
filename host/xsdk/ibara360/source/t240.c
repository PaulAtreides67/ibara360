/*
 * t240.c: test 182, TRUE 240P. The analog 480i output is switched to a real 240p scanout (a 15 kHz CRT shows every
 * line once per frame, no interlace). Only the plain 240p path is ported from the DashLaunch plugin t240.xex (kernel
 * 2.0.17559): register sequence from t240.xex by tupapa2712 (AGPL v3). Not ported: the 1280x240 .. 2560x240 widened
 * rasters, 288p / PAL-50, the DIAG and WIDE commands, the dream beacon, the SMC ANA reads and the ruta B v_init.
 * All calls from the game's menu thread (main.c).
 */

#include <stdio.h>
#include <string.h>

#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/xam.h"
#include "xsdk/present.h" /* test 188: xsdk_present_stats (system_frames: the frames XAM draws) */

#include "t240.h"

extern uint64_t tb_read(void);                   /* main.c, ltime.c (the launcher) */
extern unsigned tb_us(uint64_t a, uint64_t b);   /* main.c, ltime.c (the launcher) */
/* test 189: imports/XamShowGuideUI.S (xam.xex 0x304), imports/XamIsSysUiInvokedByXenonButton.S (0x2EA) */
uint32_t XamShowGuideUI(uint32_t user_index);
uint32_t XamIsSysUiInvokedByXenonButton(void);

unsigned long t240_emu;

/* test 183: the kernel's 17559 stamp, the one copy (achxam.c's achx_krnl_known and the launcher's probe use it):
 * the loader entry's +0x50 of xboxkrnl.exe, logged once */
#define T240_KRNL_STAMP 0x5DAA916Bu

int t240_kernel_17559(void)
{
	static int known = -1;

	if (known < 0) {
		HANDLE h = 0;
		const uint32_t r = XexGetModuleHandle("xboxkrnl.exe", &h);
		const uint32_t stamp = r == 0 && h ? *(volatile const uint32_t *)((const uint8_t *)h + 0x50) : 0;

		xsdk_log_write("KERNEL BUILD: LOADER ENTRY STAMP %08X (XexGetModuleHandle 0x%08X): %s", (unsigned)stamp,
		               (unsigned)r, stamp == T240_KRNL_STAMP ? "2.0.17559's, THE ADDRESSES APPLY" : "ANOTHER BUILD");
		known = stamp == T240_KRNL_STAMP;
	}
	return known;
}

/* the kernel's helpers (the same addresses the plugin calls, kernel 2.0.17559) */
typedef uint32_t (*FN_MMIO_RD)(uint32_t addr);
typedef void (*FN_MMIO_WR)(uint32_t val, uint32_t addr);
typedef void (*FN_VD_WRITE_ANA)(uint32_t reg, uint32_t val);
typedef void (*FN_CGPU_WRITE)(uint32_t reg, uint32_t val);

#define VdWriteAna ((FN_VD_WRITE_ANA)0x800BFB10u)
#define CGpuWrite  ((FN_CGPU_WRITE)0x800C0190u)
#define GadgetRd   ((FN_MMIO_RD)0x800C8E48u)
#define GadgetWr   ((FN_MMIO_WR)0x8010B270u)
#define MMIO_BASE  0x7FC80000u

#define T240_EVERY 3     /* the resync check: every 3rd call while on */
#define T240_LOG_FIRST 5 /* the first resyncs logged with a register dump */
#define T240_LOG_EVERY 100

typedef struct {
	uint32_t addr;
	uint32_t val;
} KPATCH;

/* the kernel's words for each mode (the plugin's tables, 7 each) */
static const KPATCH g_patches_240p[7] = {
	{0x800582C8u, 0x2601820Cu}, {0x800582CCu, 0x23232323u}, {0x8005968Cu, 0x83814068u}, {0x80059694u, 0x10B420FEu},
	{0x800D04C0u, 0x392A0000u}, {0x800CF540u, 0x60000000u}, {0x800CF544u, 0x60000000u},
};
static const KPATCH g_patches_480i[7] = {
	{0x800582C8u, 0x2651B20Du}, {0x800582CCu, 0x67672323u}, {0x8005968Cu, 0x8381406Au}, {0x80059694u, 0x10C420FFu},
	{0x800D04C0u, 0x392A0001u}, {0x800CF540u, 0x81610050u}, {0x800CF544u, 0x556B4B6Cu},
};
/* test 188: the ini's t240_kpatch (t240_set_kpatch): 2 = all 7 kernel words (default), 1 = the mode table only (the first
 * 4 words), 0 = none. kpatch_words() is the count the enable and disable paths patch */
static int g_kpatch = 2;

static int kpatch_words(void)
{
	return g_kpatch == 2 ? 7 : (g_kpatch == 1 ? 4 : 0);
}

static int t240_st = T240_KERNEL; /* until t240_probe: never on */
static int t240_on_now;
/* test 186: 1 = 240p was on and is off only because the Xbox Guide is open (t240_tick brings it back) */
static int guide_held;
/* test 187: the pad reader saw GUIDE pressed (set from any thread, cleared by t240_tick / t240_off_ex); guide_t0 =
 * tb_read() at the drop to 480i; guide_seen_open = XN_SYS_UI open seen since that drop */
static volatile int guide_press;
static uint64_t guide_t0;
static int guide_seen_open;
/* test 190 C: main.c's quiet hook (sound), 1 before and 0 after each switch t240_tick makes; NULL in the launcher */
void (*t240_quiet_hook)(int begin) = 0;
/* test 187 B: our own XAM notification listener (every area, as system_ui.c's), XNOTIFY lines logged while 240p is on,
 * while the Guide holds it off, and diag_after ticks after it goes off (600), at most 120 lines a session */
static HANDLE diag_listener;
static int diag_after;
static int diag_lines;
static char t240_text[320];
static unsigned tick_n, resyncs;
/* test 188: XamIsUIActive and XAM's drawn frames (xsdk_present_stats system_frames) at the last tick; while 240p is on a
 * rise of either drops it to 480i like the GUIDE BUTTON. probe_lines: the TRUE 240P: UI ACTIVE lines, 80 a session */
static uint32_t ui_prev;
static uint32_t sysf_prev;
static int probe_lines;
/* test 189 B: XamIsSysUiInvokedByXenonButton at the last tick (a rise while 240p is on drops it to 480i, as the others);
 * test 189 A: the pad whose L3 + R3 asked for the Guide (-1 = the GUIDE button or none), read with guide_press */
static uint32_t xenon_prev;
static int guide_show_pad = -1;
/* test 191: tb_read() at the last tick XAM drew a frame (or a Guide drop); guide_by_frames = 1 when the drop came from XAM's
 * frames alone (no XAM UI, no Xenon button): the Guide's 3 s wait does not apply; quiet_logged = the WAITING line is logged */
static uint64_t sysf_t;
static int guide_by_frames;
static int quiet_logged;

static int g_sharp_applied;
static uint32_t g_sharp_6584, g_sharp_6594;

static int g_saved_480i_valid;
static uint32_t g_saved_6014 = 0x00260206u;
static uint32_t g_saved_6018 = 0x00060000u;
static uint32_t g_saved_6528, g_saved_6538, g_saved_6584, g_saved_6594, g_saved_65c8, g_saved_65dc;

static void sync_op(void)
{
	__asm__ volatile("sync" ::: "memory");
}

static void eieio_op(void)
{
	__asm__ volatile("eieio" ::: "memory");
}

static uint32_t mmio_read(uint32_t off)
{
	uint32_t v;

	sync_op();
	v = GadgetRd(MMIO_BASE + off);
	eieio_op();
	return v;
}

static void mmio_write(uint32_t off, uint32_t val)
{
	sync_op();
	GadgetWr(val, MMIO_BASE + off);
	eieio_op();
}

/* the kernel's code: store, then the instruction cache sees the new word (dcbst, sync, icbi, sync, isync) */
static void patch_word_icache(uint32_t addr, uint32_t val)
{
	*(volatile uint32_t *)addr = val;
	__asm__ volatile("dcbst 0,%0\n\tsync\n\ticbi 0,%0\n\tsync\n\tisync" : : "r"(addr) : "memory");
}

static void apply_patches(const KPATCH *p, int count)
{
	int i;

	for (i = 0; i < count; i++)
		patch_word_icache(p[i].addr, p[i].val);
}

static void delay_5ms(void)
{
	int64_t d = -50000; /* 100 ns units, relative */

	KeDelayExecutionThread(0, 0, &d);
}

static void hana_write_both(uint32_t reg, uint32_t val)
{
	uint32_t orig7938;

	VdWriteAna(reg, val);
	delay_5ms();
	orig7938 = mmio_read(0x7938);
	mmio_write(0x7938, orig7938 & ~1u);
	mmio_write(0x7910, 1u);
	mmio_write(0x7900, 1u);
	CGpuWrite(reg, val);
	mmio_write(0x7938, orig7938);
}

static void hana_write_4(uint32_t v15, uint32_t v16, uint32_t v26, uint32_t v28)
{
	uint32_t orig7938;

	hana_write_both(0x15u, v15);
	hana_write_both(0x16u, v16);
	hana_write_both(0x26u, v26);
	hana_write_both(0x28u, v28);
	orig7938 = mmio_read(0x7938);
	mmio_write(0x7938, orig7938 & ~1u);
	mmio_write(0x7910, 1u);
	mmio_write(0x7900, 1u);
	CGpuWrite(0x00u, 0x0000005Eu);
	mmio_write(0x7938, orig7938);
}

static int is_240p_active(void)
{
	return *(volatile uint32_t *)0x800582C8u == 0x2601820Cu ? 1 : 0;
}

/* Xenos D1SCL nearest-neighbour coefficients (FilterType 7, unity = 512) into coefficient RAM (0x6578 = bank,
 * 0x657C = data). Bank 0 = vertical, bank 0x00020000 = horizontal. D1SCL locked (0x65CC) and disabled (0x6590 = 0). */
static void write_nearest_coefs(uint32_t taps, uint32_t bank_index)
{
	int total, lo_idx, hi_idx, phase, idx;

	if (taps < 1u || taps > 10u)
		return;
	mmio_write(0x6578, bank_index);
	total = 16 * (int)taps;
	lo_idx = (total - 16) / 2;
	hi_idx = (total + 16) / 2;
	for (phase = 0; phase < 9; phase++) {
		for (idx = (int)taps - 1; idx >= 0; idx -= 2) {
			const int tap_lo = idx;
			const int tap_hi = idx - 1;
			const uint32_t w_lo = (tap_lo * 16 + phase >= lo_idx && tap_lo * 16 + phase < hi_idx) ? 512u : 0u;
			const uint32_t w_hi = (tap_hi >= 0 && tap_hi * 16 + phase >= lo_idx && tap_hi * 16 + phase < hi_idx) ? 512u : 0u;
			const uint32_t hi_valid = tap_hi >= 0 ? 0x80000000u : 0u;
			const uint32_t word = hi_valid | (w_hi << 19) | 0x00008000u | (w_lo << 3);
			mmio_write(0x657C, word);
		}
	}
}

/* a 50/50 two-tap vertical deflicker (256 + 256 = 512) into bank 0 when 480i is restored */
static void write_480i_v_deflicker_coefs(uint32_t v_taps)
{
	int phase, idx, center_lo, center_hi;

	if (v_taps < 2u || v_taps > 10u)
		return;
	center_lo = (int)v_taps / 2;
	center_hi = center_lo - 1;
	mmio_write(0x6578, 0x00000000u);
	for (phase = 0; phase < 9; phase++) {
		for (idx = (int)v_taps - 1; idx >= 0; idx -= 2) {
			const int tap_lo = idx;
			const int tap_hi = idx - 1;
			const uint32_t w_lo = (tap_lo == center_lo || tap_lo == center_hi) ? 256u : 0u;
			const uint32_t w_hi = (tap_hi >= 0 && (tap_hi == center_lo || tap_hi == center_hi)) ? 256u : 0u;
			const uint32_t hi_valid = tap_hi >= 0 ? 0x80000000u : 0u;
			const uint32_t word = hi_valid | (w_hi << 19) | 0x00008000u | (w_lo << 3);
			mmio_write(0x657C, word);
		}
	}
}

/* the V_INIT pair for 240p anti-bounce: even = v_init, odd = v_init - 0x10000 */
static void calc_v_inits(uint32_t v_init_in, uint32_t *p_even, uint32_t *p_odd)
{
	*p_even = v_init_in;
	*p_odd = v_init_in >= 0x00010000u ? v_init_in - 0x00010000u : v_init_in;
}

static void sync_240p_mmio(void)
{
	uint32_t r6584, r6594, v_inc, src_w, v_taps, h_taps, d;
	uint32_t cur_even, want_even, want_odd;
	int need_coefs;

	r6584 = mmio_read(0x6584);
	r6594 = mmio_read(0x6594);
	v_inc = mmio_read(0x65C4);

	/* never touch the CRTC / scaler locks while the GPU is mid-reset or blanked */
	if (r6584 == 0u || r6594 == 0u || v_inc == 0u)
		return;

	src_w = (r6584 >> 16) & 0xFFFFu;
	v_taps = (r6594 & 0x7u) + 1u;
	h_taps = ((r6594 >> 8) & 0xFu) + 1u;
	need_coefs = (r6594 != 0u && (!g_sharp_applied || r6584 != g_sharp_6584 || r6594 != g_sharp_6594)) ? 1 : 0;

	mmio_write(0x60E8, 1);
	mmio_write(0x65CC, 0x00010000);
	mmio_write(0x6010, 0x20B);
	mmio_write(0x6030, 1);
	mmio_write(0x6528, 0); /* D1MODE_DATA_FORMAT = 0 (progressive) */

	d = mmio_read(0x6538) & 0xFFFFu;
	mmio_write(0x6538, (d << 16) | d);

	cur_even = mmio_read(0x65C8);
	calc_v_inits(cur_even, &want_even, &want_odd);
	if (cur_even != want_even)
		mmio_write(0x65C8, want_even);
	mmio_write(0x65DC, want_odd);

	/* the scaler is disabled and its coefficients reloaded only when the geometry or taps changed */
	if (need_coefs) {
		mmio_write(0x6590, 0);
		write_nearest_coefs(v_taps, 0x00000000u);
		if (src_w > 0u && src_w <= 640u)
			write_nearest_coefs(h_taps, 0x00020000u);
		mmio_write(0x6590, 1);
		g_sharp_6584 = r6584;
		g_sharp_6594 = r6594;
		g_sharp_applied = 1;
	}

	mmio_write(0x6578, 0);
	mmio_write(0x65CC, 0);
	mmio_write(0x60E8, 0);
}

static int needs_240p_mmio_sync(void)
{
	const uint32_t r6538 = mmio_read(0x6538);
	const uint32_t r65c8 = mmio_read(0x65C8);
	const uint32_t r65dc = mmio_read(0x65DC);
	const uint32_t r6584 = mmio_read(0x6584);
	const uint32_t r6594 = mmio_read(0x6594);
	uint32_t want_even, want_odd;

	if (r6584 == 0u || r6594 == 0u || mmio_read(0x65C4) == 0u)
		return 0;
	calc_v_inits(r65c8, &want_even, &want_odd);
	if (mmio_read(0x6010) != 0x20Bu || mmio_read(0x6030) != 1u || mmio_read(0x6528) != 0u ||
	    (r6538 >> 16) != (r6538 & 0xFFFFu) || r65c8 != want_even || r65dc != want_odd || !g_sharp_applied ||
	    r6584 != g_sharp_6584 || r6594 != g_sharp_6594 || mmio_read(0x6578) != 0u)
		return 1;
	return 0;
}

/* the 480i CRTC / scaler words, kept while 480i is on (before 240p is switched in) */
static void save_480i_mmio_snapshot(void)
{
	if (mmio_read(0x6010) == 0x20Cu && mmio_read(0x6110) != 0u) {
		g_saved_6014 = mmio_read(0x6014);
		g_saved_6018 = mmio_read(0x6018);
		g_saved_6528 = mmio_read(0x6528);
		g_saved_6538 = mmio_read(0x6538);
		g_saved_6584 = mmio_read(0x6584);
		g_saved_6594 = mmio_read(0x6594);
		g_saved_65c8 = mmio_read(0x65C8);
		g_saved_65dc = mmio_read(0x65DC);
		g_saved_480i_valid = 1;
	}
}

static void enable_240p(void)
{
	if (!is_240p_active())
		save_480i_mmio_snapshot();
	apply_patches(g_patches_240p, kpatch_words());
	hana_write_4(0x2601820Cu, 0x23232323u, 0x83814068u, 0x10B420FEu);
	g_sharp_applied = 0;
	sync_240p_mmio();
}

static void disable_240p(void)
{
	uint32_t even_cnt, even_v_init, odd_v_init, r6584, r6594, v_taps, cur_surf, orig7938;
	int snap_matches;

	apply_patches(g_patches_480i, kpatch_words());
	hana_write_4(0x2651B20Du, 0x67672323u, 0x8381406Au, 0x10C420FFu);

	r6584 = mmio_read(0x6584);
	r6594 = mmio_read(0x6594);
	v_taps = (r6594 & 0x7u) + 1u;
	snap_matches = (g_saved_480i_valid && r6584 == g_saved_6584 && r6594 == g_saved_6594) ? 1 : 0;

	/* 1. the CRTC and D1SCL back to the 480i timings */
	mmio_write(0x60E8, 1);
	mmio_write(0x65CC, 0x00010000);
	mmio_write(0x6010, 0x20C);
	mmio_write(0x6014, g_saved_480i_valid ? g_saved_6014 : 0x00260206u);
	mmio_write(0x6018, g_saved_480i_valid ? g_saved_6018 : 0x00060000u);
	mmio_write(0x6030, 1);
	mmio_write(0x6528, g_saved_480i_valid ? g_saved_6528 : 0u);

	if (snap_matches && g_saved_6538 != 0u) {
		mmio_write(0x6538, g_saved_6538);
	} else {
		even_cnt = mmio_read(0x6538) & 0xFFFFu;
		mmio_write(0x6538, ((even_cnt + 1u) << 16) | even_cnt);
	}

	if (snap_matches && (g_saved_65c8 != 0u || g_saved_65dc != 0u)) {
		mmio_write(0x65C8, g_saved_65c8);
		mmio_write(0x65DC, g_saved_65dc);
	} else {
		even_v_init = mmio_read(0x65C8);
		odd_v_init = (even_v_init == 0x00040000u) ? 0x00060000u : (even_v_init + 0x00020000u);
		mmio_write(0x65DC, odd_v_init);
	}

	if (r6594 != 0u) {
		mmio_write(0x6590, 0);
		write_480i_v_deflicker_coefs(v_taps);
		mmio_write(0x6590, 1);
	}

	mmio_write(0x6578, 0);
	mmio_write(0x65CC, 0);
	mmio_write(0x60E8, 0);

	/* 2. a clean framebuffer present latch (0x6110) and the HANA commit, after one field (20 ms) */
	{
		int64_t d = -200000; /* 20 ms */

		KeDelayExecutionThread(0, 0, &d);
	}
	cur_surf = mmio_read(0x6110);
	if (cur_surf != 0u)
		mmio_write(0x6110, cur_surf);
	orig7938 = mmio_read(0x7938);
	mmio_write(0x7938, orig7938 & ~1u);
	mmio_write(0x7910, 1u);
	mmio_write(0x7900, 1u);
	CGpuWrite(0x00u, 0x0000005Eu);
	mmio_write(0x7938, orig7938);

	g_saved_480i_valid = 0;
	g_sharp_applied = 0;
}

/* the registers the log shows, before and after a switch (only with the state OK: the kernel's helpers) */
static void t240_dump(const char *tag)
{
	if (t240_st != T240_OK)
		return;
	xsdk_log_write("TRUE 240P %s: 6010=%X 6014=%X 6018=%X 6030=%X 6528=%X 6538=%X 6584=%X 6594=%X 65C4=%X 65C8=%X "
	               "65DC=%X 6110=%X", tag, (unsigned)mmio_read(0x6010), (unsigned)mmio_read(0x6014),
	               (unsigned)mmio_read(0x6018), (unsigned)mmio_read(0x6030), (unsigned)mmio_read(0x6528),
	               (unsigned)mmio_read(0x6538), (unsigned)mmio_read(0x6584), (unsigned)mmio_read(0x6594),
	               (unsigned)mmio_read(0x65C4), (unsigned)mmio_read(0x65C8), (unsigned)mmio_read(0x65DC),
	               (unsigned)mmio_read(0x6110));
}

int t240_probe(const VIDEO_MODE *vm, int kernel_ok)
{
	const uint32_t hz100 = (uint32_t)(vm->refresh_rate * 100.0f + 0.5f);
	char out[64], *reason = "";
	char words[160];
	uint32_t w[7], crtc10 = 0, crtc30 = 0;
	int i, busy = 0, crtc_bad = 0;

	snprintf(out, sizeof(out), "%uX%u%c %u.%02u HZ", (unsigned)vm->display_width, (unsigned)vm->display_height,
	         vm->is_interlaced ? 'I' : 'P', (unsigned)(hz100 / 100), (unsigned)(hz100 % 100));
	words[0] = 0;

	if (!kernel_ok) {
		t240_st = T240_KERNEL;
		reason = "NOT KERNEL 17559";
	} else if (!vm->is_interlaced || vm->display_height != 480) {
		t240_st = T240_NO_480I;
		reason = "NOT A 480I OUTPUT";
	} else if (hz100 < 5500) {
		t240_st = T240_50HZ;
		reason = "A 50 HZ OUTPUT";
	} else {
		for (i = 0; i < 7; i++) {
			w[i] = *(volatile uint32_t *)g_patches_480i[i].addr;
			if (w[i] != g_patches_480i[i].val)
				busy = 1;
		}
		if (busy) {
			t240_st = T240_BUSY;
			snprintf(words, sizeof(words), "%08X %08X %08X %08X %08X %08X %08X", (unsigned)w[0], (unsigned)w[1],
			         (unsigned)w[2], (unsigned)w[3], (unsigned)w[4], (unsigned)w[5], (unsigned)w[6]);
			reason = "THE KERNEL'S VIDEO WORDS ARE NOT 480I'S (ANOTHER 240P TOOL?)";
		} else {
			crtc10 = mmio_read(0x6010);
			crtc30 = mmio_read(0x6030);
			crtc_bad = crtc10 != 0x20Cu || (crtc30 & 1u) == 0u;
			t240_st = crtc_bad ? T240_CRTC : T240_OK;
		}
	}

	switch (t240_st) {
	case T240_OK:
		snprintf(t240_text, sizeof(t240_text), "AVAILABLE (480I %u.%02u HZ, CRTC 6010=%X 6030=%X, KERNEL WORDS 480I)",
		         (unsigned)(hz100 / 100), (unsigned)(hz100 % 100), (unsigned)crtc10, (unsigned)crtc30);
		break;
	case T240_BUSY:
		snprintf(t240_text, sizeof(t240_text), "NOT AVAILABLE: %s, WORDS %s (OUTPUT %s)", reason, words, out);
		break;
	case T240_CRTC:
		snprintf(t240_text, sizeof(t240_text), "NOT AVAILABLE: THE CRTC IS NOT 480I'S (6010=%X 6030=%X) (OUTPUT %s)",
		         (unsigned)crtc10, (unsigned)crtc30, out);
		break;
	default:
		snprintf(t240_text, sizeof(t240_text), "NOT AVAILABLE: %s (OUTPUT %s)", reason, out);
		break;
	}
	return t240_st;
}

int t240_state(void)
{
	return t240_st;
}

const char *t240_msg(void)
{
	return t240_text;
}

void t240_on(void)
{
	uint64_t t0;

	if (t240_st != T240_OK || t240_on_now)
		return;
	/* test 187 B: our own listener, made once (the same call as xsdk's system_ui.c) */
	if (!diag_listener)
		diag_listener = XamNotifyCreateListener(UINT64_MAX, 10);
	t0 = tb_read();
	t240_dump("BEFORE ON");
	t240_on_now = 1; /* test 199: before the switch: a fault inside it is undone too (t240_restore) */
	__sync_synchronize();
	enable_240p();
	tick_n = 0;
	resyncs = 0;
	xsdk_log_write("TRUE 240P: ON (EMU %lu) IN %u US", t240_emu, tb_us(t0, tb_read()));
	xsdk_log_write("TRUE 240P: KERNEL WORDS %d OF 7 (INI t240_kpatch %d)", kpatch_words(), g_kpatch);
	/* test 188: the Guide signs' baseline for this ON (a count that grew while 240p was off is not a rise) */
	{
		XsdkPresentStats ps;

		xsdk_present_stats(&ps);
		ui_prev = XamIsUIActive();
		sysf_prev = ps.system_frames;
		xenon_prev = XamIsSysUiInvokedByXenonButton(); /* test 199 */
		xsdk_log_write("TRUE 240P: UI ACTIVE %u, XAM FRAMES %u AT ON", (unsigned)ui_prev, (unsigned)sysf_prev);
	}
	t240_dump("AFTER ON");
}

/* quiet (the fault handler's): no register dumps, only the one OFF line */
static void t240_off_ex(const char *why, int quiet)
{
	/* test 186: any restore cancels a pending return to 240p after the Guide */
	guide_held = 0;
	guide_press = 0; /* test 187 */
	guide_show_pad = -1; /* test 189: a combo that is not taken at this off is dropped too */
	if (!t240_on_now)
		return;
	if (!quiet)
		t240_dump("BEFORE OFF");
	disable_240p();
	t240_on_now = 0;
	diag_after = 600; /* test 187 B: the XNOTIFY lines go on for 600 ticks after 240p is off */
	if (!quiet)
		t240_dump("AFTER OFF");
	xsdk_log_write("TRUE 240P: OFF, %s (EMU %lu)", why, t240_emu);
}

void t240_off(const char *why)
{
	t240_off_ex(why, 0);
}

/* test 186: also 1 while the Guide holds 240p off (guide_held): the menus and alone_layout keep the 240p state and
 * rect then, so the Guide's open/close needs no layout rebuild */
int t240_is_on(void)
{
	return t240_on_now || guide_held;
}

/* test 187: the pad reader saw GUIDE pressed (any thread; t240_tick acts on it) */
void t240_guide_button(void)
{
	guide_press = 1;
}

/* test 189: L3 + R3 held 0.5 s on pad p (the pad readers): at true 240p the same drop as the GUIDE button, then
 * XamShowGuideUI(p) in t240_tick (XAM shows nothing for the button over 240p) */
void t240_guide_combo(int pad)
{
	if (t240_on_now) {
		guide_show_pad = pad;
		__atomic_store_n(&guide_press, 1, __ATOMIC_RELEASE); /* test 199: the pad's number first */
	}
}

/* test 188: the ini's t240_kpatch (main.c, before t240_boot); out of range values are clamped to 0..2 */
void t240_set_kpatch(int mode)
{
	if (mode < 0)
		mode = 0;
	else if (mode > 2)
		mode = 2;
	g_kpatch = mode;
}

void t240_tick(void)
{
	char tag[24];
	const int g = xsdk_system_ui_open();
	uint32_t ui, sysf; /* test 188 */
	uint32_t xenon;    /* test 189 B */
	int xr;            /* test 189 B: the Xenon button's rise this tick */
	XsdkPresentStats ps;
	int rising;

	/* test 187 B: drain our listener every call (XNOTIFY lines only while 240p is on, held or just off) */
	if (diag_listener) {
		uint32_t nid = 0, nparam = 0;
		const int logging = t240_on_now || guide_held || diag_after > 0;

		while (XNotifyGetNext(diag_listener, 0, &nid, &nparam)) {
			if (logging && diag_lines < 120) {
				diag_lines++;
				xsdk_log_write("TRUE 240P: XNOTIFY %08X PARAM %08X (EMU %lu)", (unsigned)nid, (unsigned)nparam,
				               t240_emu);
			}
		}
	}
	if (diag_after > 0)
		diag_after--;

	/* test 188: at true 240p the Guide (or any XAM dialog) shows as XamIsUIActive or as frames XAM draws: a rise of
	 * either drops 240p to 480i like the GUIDE BUTTON below (its 3 s timeout back to 240p is the same) */
	ui = XamIsUIActive();
	xenon = XamIsSysUiInvokedByXenonButton(); /* test 189 B: the diagnostic, and a rise drops 240p like the others */
	xsdk_present_stats(&ps);
	sysf = ps.system_frames;
	if (sysf != sysf_prev)
		sysf_t = tb_read(); /* test 191: the last tick XAM drew a frame (before sysf_prev is overwritten below) */
	if (t240_on_now || guide_held || diag_after > 0) {
		if ((ui != ui_prev || sysf != sysf_prev || xenon != xenon_prev) && probe_lines < 80) {
			probe_lines++;
			xsdk_log_write("TRUE 240P: UI ACTIVE %u, XENON %u, XAM FRAMES %u (+%u) (%s, EMU %lu)", (unsigned)ui,
			               (unsigned)xenon, (unsigned)sysf, (unsigned)(sysf - sysf_prev),
			               t240_on_now ? "240P" : (guide_held ? "HELD 480I" : "480I"), t240_emu);
		}
	}
	xr = t240_on_now && xenon && !xenon_prev;
	rising = t240_on_now && ((ui && !ui_prev) || sysf != sysf_prev || xr);
	ui_prev = ui;
	sysf_prev = sysf;
	xenon_prev = xenon;
	if (rising) {
		if (t240_quiet_hook) t240_quiet_hook(1); /* test 190 C */
		t240_off_ex(ui ? "UI ACTIVE" : xr ? "XENON BUTTON" : "XAM FRAMES", 0);
		if (t240_quiet_hook) t240_quiet_hook(0);
		guide_held = 1;
		guide_by_frames = !ui && !xr; /* test 191: the reason is XAM FRAMES */
		guide_seen_open = 0;
		quiet_logged = 0;
		sysf_t = tb_read();
		guide_t0 = tb_read();
		return;
	}

	/* test 187: the Guide's button drops 240p to 480i (XAM holds its Guide until 480i, so the button is ours to see) */
	if (__atomic_load_n(&guide_press, __ATOMIC_ACQUIRE)) {
		const int show = guide_show_pad; /* test 189: the L3 + R3 combo's pad, -1 for the GUIDE button */
		uint32_t r;

		guide_press = 0;
		if (t240_on_now) {
			if (t240_quiet_hook) t240_quiet_hook(1); /* test 190 C */
			t240_off_ex(show >= 0 ? "GUIDE COMBO" : "GUIDE BUTTON", 0); /* also clears guide_show_pad: read above */
			if (t240_quiet_hook) t240_quiet_hook(0);
			if (show >= 0) { /* test 189 A: XAM shows the Guide for the combo at 480i; 0 = OK, else pad 0xFF */
				r = XamShowGuideUI((uint32_t)show);
				xsdk_log_write("TRUE 240P: XamShowGuideUI(%d) = %08X (EMU %lu)", show, (unsigned)r, t240_emu);
				if (r != 0) {
					r = XamShowGuideUI(0xFF);
					xsdk_log_write("TRUE 240P: XamShowGuideUI(%d) = %08X (EMU %lu)", 0xFF, (unsigned)r, t240_emu);
				}
			}
			guide_held = 1;
			guide_by_frames = 0; /* test 191 */
			guide_seen_open = 0;
			quiet_logged = 0;
			sysf_t = tb_read();
			guide_t0 = tb_read();
			return;
		}
	}
	/* test 186: the Xbox Guide does not show over true 240p: 480i while it is open, 240p again when it closes */
	if (t240_on_now && g) {
		if (t240_quiet_hook) t240_quiet_hook(1); /* test 190 C */
		t240_off_ex("GUIDE OPEN", 0);
		if (t240_quiet_hook) t240_quiet_hook(0);
		guide_held = 1;
		guide_by_frames = 0; /* test 191 */
		guide_seen_open = 1;
		quiet_logged = 0;
		sysf_t = tb_read();
		guide_t0 = tb_read();
		return;
	}
	if (guide_held) {
		/* test 190 B: the Guide counts as seen on XamIsUIActive (ui) or XN_SYS_UI (g) only: not the XAM frame count
		 * (XAM can draw before the notify sets g) and not XENON (it stays 1 after the Guide closes) */
		if (!guide_seen_open && (g || ui)) {
			guide_seen_open = 1;
			xsdk_log_write("TRUE 240P: THE GUIDE OPENED %u MS AFTER 480I (EMU %lu)",
			               tb_us(guide_t0, tb_read()) / 1000u, t240_emu);
		}
		if (g || ui)
			return;
		/* test 191: XAM's closing fade draws its last frames after the Guide's notify: hold 480i until XAM has drawn none
		 * for 250 ms, so 240p is back right after the Guide closes */
		if (tb_us(sysf_t, tb_read()) < 250000u) {
			if (!quiet_logged && guide_seen_open) {
				quiet_logged = 1;
				xsdk_log_write("TRUE 240P: THE GUIDE CLOSED, WAITING FOR XAM'S LAST FRAMES (EMU %lu)", t240_emu);
			}
			return;
		}
		/* test 187: wait up to 3 s for XAM's Guide to open after the drop, then go back to 240p anyway (test 191: not for a
		 * drop that came from XAM's frames alone) */
		if (!guide_by_frames && !guide_seen_open && tb_us(guide_t0, tb_read()) < 3000000u)
			return;
		guide_held = 0;
		if (t240_quiet_hook) t240_quiet_hook(1); /* test 190 C */
		t240_on();
		if (t240_quiet_hook) t240_quiet_hook(0);
		xsdk_log_write(guide_seen_open ? "TRUE 240P: BACK ON, THE GUIDE CLOSED (EMU %lu)"
		               : guide_by_frames ? "TRUE 240P: BACK ON, XAM STOPPED DRAWING (EMU %lu)"
		                                 : "TRUE 240P: BACK ON, NO GUIDE CAME IN 3 S (EMU %lu)", t240_emu);
		return;
	}

	if (!t240_on_now || mmio_read(0x6110) == 0u) /* scanout off: nothing to keep */
		return;
	if (++tick_n % T240_EVERY)
		return;
	if (!needs_240p_mmio_sync())
		return;
	sync_240p_mmio();
	resyncs++;
	if (resyncs <= T240_LOG_FIRST) {
		snprintf(tag, sizeof(tag), "RESYNC %u", resyncs);
		t240_dump(tag);
	}
	if (resyncs % T240_LOG_EVERY == 0)
		xsdk_log_write("TRUE 240P: RESYNC %u", resyncs);
}

void t240_restore(const char *why)
{
	/* the fault handler's call is quiet: reads of the registers there could fault again */
	t240_off_ex(why, strcmp(why, "FAULT") == 0);
}
