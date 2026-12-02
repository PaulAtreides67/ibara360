/* Test 72, the launcher's sound: the PS2 port's menu sounds and title voices (gen/launcher, LSND_*), mixed at 48 kHz
 * on a thread of their own, handed to the kernel's audio driver as the games' sound.c does; test 75: the gallery's
 * music, in stereo. Test 163: the title voices come from cdvoice.bin when present (lsound_play_lr, lsound_resample44). */
#ifndef LSOUND_H
#define LSOUND_H

#include <stdint.h>

#define LS_GAIN 0.39f    /* the PS2's volumes kept apart as they are, KAKATTE (88) peaking at 0.41; test 76: half of
                          * test 75's 1.4 (user: "reduce IBARA, KAKATTE and the other sound effects' volume by about
                          * 50%"; the gallery's music, MUS_LEVEL, as it was); test 77: 0.9 x test 76's 0.7 (user:
                          * "further reduce the launcher's volume of everything by 10%", MUS_LEVEL too). Test 89 (user's
                          * todo list: "launcher and gallery: all sounds and music should match the volume of the
                          * games", then "same loudness"): EBU R128 on the PC harness, the game's IBARA voice (VOICE
                          * TEST, VOICE 100%) -25.3 LUFS, test 77's IBARA here -21.1: 0.63 x 10^(-4.2 / 20) */

/* the driver client and the mixer thread; 0 = started */
int lsound_start(void);

/* sound id (LSND_*) from its start, at the PS2 port's volume; any thread */
void lsound_play(int id);

/* the driver client unregistered (before the title hands the console on) */
void lsound_stop(void);

/* the sounds still playing (the launch waits for DECIDE's end; the music does not count) */
int lsound_busy(void);

/* Test 75, the gallery's music: an MP3 (the caller keeps the bytes for good), decoded on the mixer thread and looped.
 * Returns its sample rate (its first frame decoded), 0 = no MP3 frame in it. Set it once, before the first play. */
int lsound_music_set(const unsigned char *mp3, unsigned n);

/* from its start, fading in (any thread) */
void lsound_music_play(void);

/* fading out, then silent */
void lsound_music_stop(void);

/* still sounding (or a command not yet taken) */
int lsound_music_on(void);

/* the times it went round to its start */
unsigned lsound_music_loops(void);

/* Test 121 (STORY): a second music source, the PCM in RAM: 44.1 kHz stereo s16 (lr: frames of L R, frames of them),
 * looped from loop_start (frames) at its end; the caller keeps the data for good. Set it once, before the play. */
void lsound_music_set_pcm(const int16_t *lr, unsigned frames, unsigned loop_start);

/* Test 121: the source of the next lsound_music_play: 0 = the MP3 (lsound_music_set), 1 = the PCM above */
void lsound_music_choose(int pcm);

/* Test 121: the RMS (full scale 1.0) of an MP3 in memory over all its frames, for the log; *frames its frames per
 * channel; 0 when it has none. Decodes it on the calling thread (not the mixer's). */
double lsound_mp3_rms(const unsigned char *mp3, unsigned n, unsigned *frames);

/* test 158: a one-shot jingle, 48 kHz stereo s16 (CPU order, L R interleaved); the caller keeps it for good */
void lsound_jingle_set(const int16_t *lr, unsigned frames);
void lsound_jingle_play(void);  /* from its start */
void lsound_jingle_stop(void);  /* 0.25 s linear fade out */
int lsound_jingle_on(void);

/* test 163: resample 44.1 kHz stereo s16 (lr: frames of L R) to 48 kHz stereo s16 with the 147:160 sinc table
 * (rs_init safe to call before the mixer thread); returns malloc'd 48 kHz buffer, *out_frames = its frames */
int16_t *lsound_resample44(const int16_t *lr, unsigned frames, unsigned *out_frames);

/* test 163: play a 48 kHz stereo s16 clip (lr48, frames) at gain; any thread, queued to the mixer like lsound_play.
 * 2 stereo slots (a new one takes a free slot, else the oldest); counted in lsound_busy(). */
void lsound_play_lr(const int16_t *lr48, unsigned frames, float gain);

#endif
