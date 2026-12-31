/* Test 72, the launcher's sound: the PS2 port's menu sounds and title voices (gen/launcher, LSND_*), mixed at 48 kHz
 * on a thread of their own, handed to the kernel's audio driver as the games' sound.c does; test 75: the gallery's
 * music, in stereo. Test 163: the title voices come from cdvoice.bin when present (lsound_play_lr, lsound_resample44). */
#ifndef LSOUND_H
#define LSOUND_H

#include <stdint.h>

#define LS_GAIN 0.39f    /* scales every PS2 volume (of 128) alike. Matches the games' loudness (EBU R128 on the PC harness): the
                          * IBARA voice was -21.1 LUFS here at 0.63 and is -25.3 in the game (VOICE TEST, VOICE 100%):
                          * 0.63 x 10^(-4.2 / 20) */

/* starts the mixer thread and the driver client, once: not to be called again, even after a failure. 0 = started, -1 = no
 * memory, -2 = no thread, -3 = no driver client; after a failure the other calls are safe and silent */
int lsound_start(void);

/* sound id (LSND_*) from its start, at the PS2 port's volume; any thread, one call at a time (no lock) */
void lsound_play(int id);

/* the driver client unregistered (before the title hands the console on) */
void lsound_stop(void);

/* the sounds still playing (the launch waits for DECIDE's end; the music and the jingle do not count); 0 without a driver */
int lsound_busy(void);

/* Test 75, the gallery's music: an MP3 (the caller keeps the bytes for good), decoded on the mixer thread and looped.
 * Returns its sample rate (its first frame decoded), 0 = no MP3 frame in it. Set it once, before the first play. */
int lsound_music_set(const unsigned char *mp3, unsigned n);

/* from its start, fading in; any thread, one call at a time (no lock) */
void lsound_music_play(void);

/* fading out, then silent */
void lsound_music_stop(void);

/* still sounding, or a command not yet taken; 0 without a driver */
int lsound_music_on(void);

/* the times it went round to its start */
unsigned lsound_music_loops(void);

/* test 158: a one-shot jingle, 48 kHz stereo s16 (CPU order, L R interleaved); the caller keeps it until
 * lsound_jingle_on() is 0, and sets it again before another play */
void lsound_jingle_set(const int16_t *lr, unsigned frames);
void lsound_jingle_play(void);  /* from its start */
void lsound_jingle_stop(void);  /* 0.25 s linear fade out */
int lsound_jingle_on(void);     /* still sounding, or a command not yet taken; 0 without a driver */

/* test 163: 44.1 kHz stereo s16 (frames L R pairs at lr) resampled to 48 kHz, in a new malloc'd buffer of *out_frames
 * pairs; NULL and *out_frames 0 = no input or no memory. May be called before lsound_start. */
int16_t *lsound_resample44(const int16_t *lr, unsigned frames, unsigned *out_frames);

/* test 163: play a 48 kHz stereo s16 clip (lr48, frames) at gain; any thread, one call at a time
 * (no lock), queued to the mixer like lsound_play. 2 stereo slots (a new one takes a free slot, else the oldest); counted in lsound_busy(). */
void lsound_play_lr(const int16_t *lr48, unsigned frames, float gain);

#endif
