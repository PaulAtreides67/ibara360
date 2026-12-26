/* t240.h: test 182, TRUE 240P (analog 480i -> real 240p scanout on a CRT; kernel 2.0.17559 only). t240.c.
 * Call from the thread that runs t240_tick, except t240_guide_button and t240_guide_combo (any thread) and
 * t240_restore (also the fault handler). */
#ifndef T240_H
#define T240_H

#include <stdint.h>

#include "xsdk/kernel.h" /* VIDEO_MODE */

enum { T240_OK, T240_NO_480I, T240_50HZ, T240_KERNEL, T240_BUSY, T240_CRTC };

/* test 183: 1 = the kernel is 2.0.17559 (its stamp, logged once): the one copy of the check (t240.c) */
int t240_kernel_17559(void);

/* once, after the display's VdQueryVideoMode (main.c, the DISPLAY: OUTPUT line): sets the state and the message.
 * kernel_ok = t240_kernel_17559() */
int t240_probe(const VIDEO_MODE *vm, int kernel_ok);
int t240_state(void);
/* the probe's words after "TRUE 240P: ", e.g. "AVAILABLE (480I 59.94 HZ, ...)" or "NOT AVAILABLE: ... (OUTPUT ...)" */
const char *t240_msg(void);

/* the 240p path on / off; t240_on does nothing unless the state is T240_OK, t240_off also cancels a pending return to
 * 240p after the Guide */
void t240_on(void);
void t240_off(const char *why);
int t240_is_on(void); /* 1 while 240p is on, or off only until the Guide closes */
/* every displayed frame, from the same place as achx_kdi_tick (main.c): the scaler resyncs while on */
void t240_tick(void);
/* test 187: the pad reader saw GUIDE pressed (any thread; t240_tick acts on it) */
void t240_guide_button(void);
/* test 189: L3 + R3 held 0.5 s on pad p (the pad readers, any thread): at true 240p, 480i and XamShowGuideUI(p) */
void t240_guide_combo(int pad);
/* test 188: the ini's t240_kpatch (main.c calls it before t240_boot; the launcher keeps the default): which kernel words
 * TRUE 240P patches. 2 = all 7 (default), 1 = the mode table only (the first 4 words), 0 = none (diagnostic) */
void t240_set_kpatch(int mode);
/* before a hand-off, exit or fault: t240_off if on (safe any time, any number of times) */
void t240_restore(const char *why);

/* the emulated frame count for the log lines; main.c sets it before each t240_tick */
extern unsigned long t240_emu;
/* test 190 C: called with 1 before and 0 after each switch t240_tick makes (main.c quiets the sound); NULL = none (launcher) */
extern void (*t240_quiet_hook)(int begin);

#endif
