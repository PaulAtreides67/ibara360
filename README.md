# Ibara for Xbox 360
**This project was made with the help of AI: Anthropic's Claude (Opus 5.5)**

**Everything was developed and tested on a real Xbox 360 (a Jasper with RGH 1.2). All three games can be played from start to finish. See [Known issues](#known-issues) for what is still open.**

**NOT SURE HOW TO GET AROUND THE MENUS?**

**Press Start during the demo to open the main menu.
Press Back during a run to pause the game.
If the continue screen comes up, press Start to keep playing.**

**Version 1.10** (December 2026). See [PATCH_NOTES.md](PATCH_NOTES.md) for what's new.

**Video preview:**

[![Watch the video](https://img.youtube.com/vi/lm_PT4kzotY/hqdefault.jpg)](https://www.youtube.com/embed/lm_PT4kzotY)

Cave's arcade shooters **Ibara** (2005) and **Ibara Kuro: Black Label** (2006), plus the PlayStation 2 port's
**Arrange mode**, running natively on the Xbox 360. You get the arcade board's slowdown, a full menu system, save states,
replays, a training mode, info panels beside the game, the PS2 port's front end and soundtrack, and optional
Xbox Live-style achievements.

## Screenshots

The games were captured on a real Xbox 360. The three launcher and GALLERY pictures were rendered on a PC from the
launcher's own code.

<p align="center">
  <img src="docs/screenshots/launcher.jpg" width="49%" alt="The launcher: PS2 port front end">
  <img src="docs/screenshots/gallery.jpg" width="49%" alt="GALLERY: the page thumbnails">
  <br><sub>The PS2 port's front end as the launcher: all three games and the GALLERY</sub>
</p>
<p align="center">
  <img src="docs/screenshots/ibara_gadgets.jpg" width="49%" alt="Ibara with the M3 GADGETS beside it">
  <img src="docs/screenshots/ibara_valley.jpg" width="49%" alt="Ibara: rank, medals, score breakdown, music">
  <br><sub>M3 GADGETS fill the sides of a 16:9 screen: rank to four decimals, next drop, medals, bullets, boss HP and timer, score breakdown, music, controls</sub>
</p>
<p align="center">
  <img src="docs/screenshots/arrange.jpg" width="49%" alt="ARRANGE mode with its rose popups">
  <img src="docs/screenshots/black_label_xtc.jpg" width="49%" alt="Black Label with its XTC gadget">
  <br><sub>The PS2 Arrange mode running on the arcade game, and Black Label's XTC gauge</sub>
</p>
<p align="center">
  <img src="docs/screenshots/training.jpg" width="49%" alt="TRAINING page">
  <img src="docs/screenshots/cheats.jpg" width="49%" alt="CHEATS page">
  <br><sub>TRAINING (any stage, the boss, rank, game speed) and CHEATS (a run with cheats on doesn't save its score or replay)</sub>
</p>
<p align="center">
  <img src="docs/screenshots/battle_history.jpg" width="49%" alt="BATTLE HISTORY">
  <img src="docs/screenshots/book.jpg" width="49%" alt="A GALLERY page with its English translation">
  <br><sub>BATTLE HISTORY of all your runs, and a page of the launcher's GALLERY with its English translation</sub>
</p>
<p align="center">
  <img src="docs/screenshots/ibara_boss_intro.jpg" width="49%" alt="Boss intro">
  <img src="docs/screenshots/arrange_title.jpg" width="49%" alt="ARRANGE title screen">
  <br><sub>The arcade's own presentation, with the PS2 port's artwork and higher-quality soundtrack</sub>
</p>

## The game

**Ibara** (鋳薔薇, "cast-iron rose") came out in Japanese arcades on July 15, 2005, on Cave's CV1000-B board,
published by AMI. It was directed and programmed by Shinobu Yagawa, the programmer behind *Recca* and Raizing's
*Battle Garegga*, and it was his first game for Cave after he left Raizing. The music is by Shinji Hosoe, and the world
and characters are by Cave's lead designer Akira Wakabayashi.

It plays like a successor to *Battle Garegga*: biplanes and steam-powered machines, a power-up system with option
formations, a medal chain at the heart of the scoring, and a rank system that raises the difficulty in real time
as you collect items and deal damage. The only reliable way to bring the difficulty back down is to die. Yagawa has said
that rank was "one of my methods for increasing income for arcade operators", since arcade income depends on how long
people keep playing.

Two negotiators, Bond and Dyne, are sent to stop Teresa Rose and her daughters, who lead a mechanical army bent on
conquering the world. Across six stages they fly through the skies of Edelweiss, all the way to Teresa's Rose Garden,
where her huge robot army is built.

**Ibara Kuro: Black Label** followed on February 10, 2006, in limited distribution. It was made in answer to players'
complaints about the original and borrowed several ideas from the PS2 port's Arrange mode: cancelling bullets with
bombs can now bring the rank down, but the rank also climbs much faster.

The **PlayStation 2 port**, published by Taito in Japan on February 23, 2006, added the Arrange mode, with its own
rank rules that you can partly steer by cancelling bullets with bombs and the Hadou cannon. The port itself is
generally considered weak: long loading between stages, a blurry interlaced picture in a game where the bullets are
already hard to see, a shortened first stage, and almost none of the arcade's slowdown.

A sequel, *Pink Sweets: Ibara Sorekara*, reached arcades on April 21, 2006.

## Why Ibara? Why Xbox 360?

The Xbox 360 became Cave's home console of choice: *Mushihimesama Futari*, *Deathsmiles*, *Espgaluda II*, *Guwange*,
*DoDonPachi Resurrection*, *Akai Katana*, *DoDonPachi SaiDaiOuJou* and more were all ported to it. Even Ibara's
sequel came to the 360, on the *Muchi Muchi Pork! & Pink Sweets* disc in 2011.

Ibara itself never did. Its only home version is the PS2 port, and Black Label never got a home release at all.
ibara360 fills that gap: both arcade versions and the PS2 Arrange mode, on the console that got almost every other
Cave shooter of its era.

## How it works

This isn't an emulator. The arcade games' code was translated into native Xbox 360 code, and it runs on a
recreation of Cave's CV1000 arcade board (its graphics chip, sound chip, save memory and clock). The slowdown
comes from a timing model fitted to recordings of the real arcade board.

The PS2 port's Arrange mode was rebuilt as a patch to the arcade game, so it runs with the arcade's graphics,
sound and slowdown. It could even be played as its own ROM in MAME.

## Features

### Games
- **Ibara**: the original game, with its Normal, Harder and Extended modes.
- **Ibara Kuro: Black Label**: the updated re-release, still officially arcade-exclusive.
- **Ibara Arrange**: the PS2 port's Arrange mode, which Black Label borrowed ideas from, with its own twists and turns.

### Picture
- 720p output (scaled to 1080p), 16:9 or 4:3, integer scaling, scanlines and TATE (vertical screen) support. The
  picture is fully customizable, like in Cave's own retail ports.
- **TRUE 240P** for CRTs on an analog 480i output (while it is on, hold L3+R3 to open the Xbox Guide).
- FILTER (including BICUBIC and LANCZOS) and SCREEN COLOR (brightness, gamma, contrast and saturation for each screen style).

### M3 GADGETS
- Inspired by M2's ShotTriggers: info panels beside the game, in 16:9 and 4:3 layouts. Each one can be turned on or off.
- The look is based on Baf and Olifante's MAME artwork for Ibara, with official Cave art of the pilots (from the PS2
  port and the Insanity DVD booklet).
- **STAGE MAP** (16:9): the stage map from Cave's official Ibara website, showing where you are, plus the stage's boss.

### Menus
- The PS2 port's menus, in English or Japanese. They need `ps2data.bin` from `ps2extract` (see Installing).
- **TRAINING MODE**: start on any stage, skip straight to the boss, set the starting rank, show hitboxes.
- **SAVE STATES** and **REPLAYS**, built into the game.
- Every button can be remapped, and AUTO SHOT can be set to 10, 12, 15, 20 or 30 Hz.
- Sound test and debug menu.
- **Pause menu** (press Back during a run) with save/load states and options.

### Save states and replays
- 10 save state slots per game, each with a preview picture.
- Replays: after a finished run's name entry you can save the replay, which plays back up to the CAVE logo, with a
  pause menu and LB / RB to change the speed. Up to 30 replays can be saved.
- Loading a save state means the run's score won't count.

### Sound
- The arcade's original soundtrack at 48 kHz, or the PS2 port's higher-quality soundtrack. Mono or stereo.
- CD voices: the character voices from the Ibara soundtrack CD in stereo (VOICES ARCADE / CD), either at the arcade's
  pitch and timing or the CD's own (VOICE MATCH), plus five unused alternate takes (ALT TAKES).
- Separate volume sliders for music, sound effects, voices and attract mode.
- The attract volume controls the title and demo sound; the character call at the start of a run still follows the
  voice volume.

### Launcher
- The PS2 port's front end: its title screen, mode select and NOW LOADING screen, in 16:9, 4:3 and TATE (the launcher
  follows the games' ROTATION setting; LT / RT rotate it).
- **GALLERY**: the Insanity DVD booklet "The Lunatic Ibara Book" (94 pages of artwork, game guides and interviews), plus
  10 pages of artwork from the PS2 port's own gallery. Pick a page from the thumbnails, zoom in with A, and press X for
  the English translation. "Endress Train" from "Ibara Remix Tracks" plays in the background.
- Each game is its own program (`.bin`), and the launcher and the games switch to each other directly.

### Achievements
- 34 achievements across the three games.
- Off by default (turn them on in the Debug menu), so you can play on a profile that goes online without risking a ban
  for homebrew achievements. **Either way, a separate offline profile is recommended.**

### Saves and everything else
- High scores and settings are kept in EEPROM saves, just like in MAME, in `<drive>:\ibara360`, together with the
  settings ini, save states, replays and a small loading index.
- The clock in stage 6 shows the console's time.
- DEBUG MENU: the arcade's service menu, reset the high score tables, staff roll protection, attract demos on/off.

## What you need

- An RGH/JTAG or softmodded (BadUpdate, ABadAvatar, Peer Pressure) Xbox 360 with a dashboard that can launch unsigned
  .xex files (Aurora, for example).
- Your own MAME ROM sets **ibara.zip** and **ibarablk.zip** (not included). ibara360 checks each ROM by its CRC32,
  so the file names inside the zips don't matter, but the contents must be these:

  `ibara.zip` (Ibara Arrange uses it too)

  | ROM | Size | CRC32 | MD5 |
  |---|---|---|---|
  | ibara_u4 | 2,097,152 | d5fb6657 | 3d7ab67965c9ec58e67fd5ddcd84821f |
  | u2 | 138,412,032 | 55840976 | 588dcbd31487722147fe7b17b4c4c2be |
  | u23 | 4,194,304 | ee5e585d | fd87a95f4b8b5b00674a8d62cd62f539 |
  | u24 | 4,194,304 | f0aa3cb6 | a361182bd49f72f9da2a76f42ad7b2fc |

  `ibarablk.zip` (Ibara Kuro: Black Label)

  | ROM | Size | CRC32 | MD5 |
  |---|---|---|---|
  | ibarablk_u4 | 2,097,152 | ee1f1f77 | 90d0f2fc7beb3c2545f6ff0ceddd2017 |
  | ibarablk_u2 | 138,412,032 | 5e46be44 | 30baa3c1ddbc32b6b2960f4ebae2cc7e |
  | u23 | 4,194,304 | a436bb22 | f86f993234651b3adf43b8074e44f30c |
  | u24 | 4,194,304 | d11ab6b6 | bc4386b37f38c5e61cea792e851872e9 |

- An ISO of your own Japanese Ibara PS2 disc (SLPM-66301, not included). It's needed for the menus, Arrange mode,
  the PS2 soundtrack and the last 10 pages of the GALLERY.
  `Ibara (Japan).iso`: 3,932,848,128 bytes, MD5 `6ba671b5d23155b8254b6f4cefc90ae2`.

## Installing

1. Unpack the release zip on a Windows PC. It has the launcher `ibara360.xex`, the three games, `ps2extract.exe`
   and the data files below.
2. Drag `Ibara (Japan).iso` onto `ps2extract.exe`. It checks the disc's files, then writes
   `ps2data.bin` and `ps2music.bin` to a folder called `ibara360 ps2data` next to the ISO.
3. Copy these into one folder on the Xbox 360's hard drive or a USB drive (for example `Hdd1:\apps\ibara360`):
   - `ibara360.xex` and the three games: `ibara.bin`, `ibarablk.bin`, `ibaraarr.bin` (Aurora only lists
     `ibara360.xex`, which starts the others)
   - `ps2data.bin` and `ps2music.bin`
   - `ibaraweb.dat`, `ibarabook.dat`, `ibarabook_en.txt` and `cdvoice.bin` (for STAGE
     MAP, the GALLERY with its English translation, and the CD voices)
4. Put the arcade ROMs `ibara.zip` and `ibarablk.zip` in that same folder.
5. Start `ibara360.xex` from Aurora. The first time each game starts, it also writes its loading index, so later
   starts are a little faster.

## Building (for developers)

The launcher and the games are built with [xsdk](https://github.com/xenosworks/xsdk), an open-source SDK for retail-kernel
Xbox 360 titles, in a Docker container. The command needs an `xsdk-base:1` image (Debian 13 with CMake and Ninja) and
xsdk's GCC 15 toolchain in the `xsdk-gcc` volume. Replace the two `C:\New folder` paths with your checkouts of this
repository and of xsdk. From Git Bash on Windows:

```
MSYS_NO_PATHCONV=1 docker run --rm --memory=5g -v xsdk-gcc:/opt/xsdk-gcc \
  -v "C:\New folder\ibara360:/p" -v "C:\New folder\xsdk-src\xsdk:/xsdk:ro" -v xsdk-ibara360:/b \
  xsdk-base:1 sh /p/host/xsdk/ibara360/build.sh ibara ibarablk ibaraarr ibara360
```

The finished files end up in `host/xsdk/ibara360/out`.

The arcade games' SH-3 programs are recompiled to PowerPC C code (about 1,340 functions per game) and run on a
re-implementation of the CV1000 board: the blitter, the YMZ770 sound chip, the EEPROM, the real-time clock and the NAND
flash. The PS2 Arrange code is rebuilt as SH-3 patches on the arcade program.

- `host/xsdk/ibara360`: the Xbox 360 side (video, sound, pads, menus, GADGETS, ROM loading, saves, replays,
  achievements) and the launcher
- `runtime`: the CV1000 board (SH-3 runtime, blitter, YMZ770, EEPROM, clock, timing model)
- `gen`: generated sources: the recompiled programs (`ibara_drc`, `ibarablk_drc`, `ibaraarr_drc`), the Arrange
  patch, the GADGETS art, and the launcher's music and boot intro
- `tools/ps2extract`: the PS2 disc extractor (`build.sh` builds the .exe in Docker)
- `tools/web`: builds `ibaraweb.dat` from a mirror of Cave's official Ibara website
- `tools/book`: builds `ibarabook.dat` from scans of the Insanity DVD booklet ("The Lunatic Ibara Book");
  `ibarabook_en.txt` is its English translation

## Credits

- ibara360: written by [Claude](https://claude.ai) (Anthropic); tested on the Xbox 360 by PaulAtreides67
- Ibara, Ibara Kuro: Black Label, the PS2 port's Arrange mode, art and music: Cave (the PS2 port was published by Taito)
- GADGETS background: Baf and Olifante's MAME artwork for Ibara
- YMZ770 decoder: based on MAME's (BSD-3-Clause; Olivier Galibert, R. Belmont, MetalliC)
- Buffi's CV1000 research on the blitter and slowdown
- STAGE MAP art: Cave's official Ibara website
- GALLERY: INH (Insanity Naked Hunter)'s superplay DVD "The Lunatic - Ibara" and its booklet
- CD voices: SuperSweep's "IBARA Original Sound Track"
- GALLERY music: "Endress Train" from "Ibara Remix Tracks"
- [xsdk](https://github.com/xenosworks/xsdk) (MIT), zlib, minimp3 (CC0), stb_image (public domain)

## Sources

- [Ibara (Wikipedia)](https://en.wikipedia.org/wiki/Ibara_(video_game)): dates, staff, rank, Black Label
- [Ibara (shmups.wiki)](https://shmups.wiki/library/Ibara): game systems, Black Label, the PS2 port's issues
- [Ibara: 2006 developer interview (shmuplations)](https://shmuplations.com/ibara/): Akira Wakabayashi on the world,
  characters and stages, from the Ibara superplay DVD
- [Cave Shooting History interviews (shmuplations)](https://shmuplations.com/cavestghistory/): Shinobu Yagawa on rank
- [Muchi Muchi Pork! (Wikipedia)](https://en.wikipedia.org/wiki/Muchi_Muchi_Pork!): the Xbox 360 disc with Pink Sweets
