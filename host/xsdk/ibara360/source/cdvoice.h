/* Test 160 (CD VOICES, the SOUND page's VOICES / MATCH / ALT TAKES: work/cdvoice/SPEC2.md): the Ibara OST's voice
 * clips (cdvoice.bin beside the .xex files, tools/cdvoice/mkcdvoice.py) played in place of the board's YMZ770 voice
 * phrases, and the five unused arcade alternate takes.
 *
 * How (ps2music.c's design): the game's chip writes are not changed - the board chip (zm) and the sound test chip (zt)
 * run exactly as before, so timing, replays, save states and the chip hash stay identical. At a key-on the key-on hook
 * (ymz_keyon_hook, runtime/ymz770.c, sound thread inside ymz_run at the write's chip time) picks the source: a CD
 * clip's MATCH or CD variant when VOICES = CD and the file is good, else a decoded arcade alternate take when ALT TAKES
 * maps that phrase, else nothing. With a source it hushes that channel's output for this key-on (ymz_voice_hush: sets
 * voice_hush, applied to the new phrase's gk at block start - output only, never chip state/status) and starts a host
 * voice on a slot tied to (chip, channel) at the key-on's chip time + 16 chip samples (sndout.c: output lags the chip by
 * 16 input samples). The host voice's gain mirrors ymz770.c chip_sample+final_stage: (vol2/128)*(pan/128)*
 * (cat_gain/32768)*(gk/256)*(vlma/2^(7-bsl)), mute -> 0; gk = ymz_phrase_k[keyed p] latched at key-on, 0 for good once hushed (test 195) so attract hush applies;
 * cat/att latched at key-on (ymz_gain_main/ymz_gain_att board, ymz_gain_test test). Stops at clip end, key-off
 * (ymz_keyoff_hook, not IKUZE key-off), new key-on/stop of same channel, sound_cut, state load, game change; no save
 * state. Mix: sound.c sound thread after sndout take, like ps2music_mix (44.1 kHz CD through ps2music 32-tap sinc
 * 147:160; 16 kHz arcade takes 1:3 polyphase). Up to 8 host voices. */
#ifndef CDVOICE_H
#define CDVOICE_H

#include <stdint.h>

enum { CDV_NONE, CDV_CHECKING, CDV_OK, CDV_MISSING, CDV_BAD };

/* game thread, once at boot (after ps2data/ps2music init): starts the reader thread that checks and loads cdvoice.bin
 * and decodes the five arcade alternate takes (160-164) with ymz_decode_phrase. */
void cdvoice_init(void);
int cdvoice_state(void);            /* CDV_* */
const char *cdvoice_why(void);      /* why not CDV_OK, for the SOUND page's grey line */

/* the SOUND page rows (game thread): voices 0 = ARCADE, 1 = CD; match 0 = ARCADE (MATCH variant), 1 = CD (CD variant);
 * alt_takes 0 = OFF, 1 = ON. */
void cdvoice_set_voices(int cd);
void cdvoice_set_match(int cd);
void cdvoice_set_alt(int on);
int cdvoice_active(void);           /* VOICES = CD and the file good */

/* game thread, every vblank: the sound thread's records as log lines (only while the frame log is on). */
void cdvoice_vblank(void);

/* sound thread (sound.c): cdvoice_attach after snd_out_init (out_step = sndout's output spacing, cycles << 16);
 * cdvoice_mix on each run of output frames taken from sndout (n stereo int16, in order: the host voices added);
 * cdvoice_skip on frames taken and dropped (sound_cut). cdvoice_clear stops all host voices (sound_cut / state load /
 * game change). */
void cdvoice_attach(uint64_t out_step);
void cdvoice_mix(int16_t *lr, int n);
void cdvoice_skip(int n);
void cdvoice_clear(void);

/* sound thread, from ymz_slot_hook dispatcher on a load (no save-state record: all host voices cleared). */
void cdvoice_slot_hook(int load, int slot, uint64_t time);

#endif
