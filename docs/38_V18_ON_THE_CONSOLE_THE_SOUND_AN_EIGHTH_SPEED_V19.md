# 38 - V18 on the console: every sound at an eighth of its speed. The SCSP's clock; V19 measures it

6 Dec 2026. The owner, V18 on the console (capture `2026-12-06_10-50-37.mp4`: the load, the title, demo 1 with its
sounds, the menu, BEST PILOTS): **"You fucked up the audio, why? sound effects and cdda are totally messed up"**.

The short answer: the capture's sound is every effect at 1/7.83 of its speed, and that figure moves while the capture
runs. V18's sound code and sound data are V17's, byte for byte. A pitch that drifts is no register's value: it is the
sound chip's clock, which the program does not set. **Why the clock was slow in that run is not found, and whether V18
has any part in it is not known** - section 4 says what would tell.

## 1. What the capture's sound is

The same scene exists from V17 (`2026-12-05_23-43-13.mp4`) and from Ymir (`YMIR_WAV`, the V18 kit).
`ffmpeg -i <capture> -ac 1 -ar 48000 <wav>`, then:

- **The effects start when they should and last eight times as long.** From the title's first sound: V17 and Ymir at
  0, 2, 6 and 16 s (bursts of 0.8, 0.8 and 2.1 s - commands 6D, 6D, 56, then the demo's); V18's capture: a swell from
  0 to 6 s, a step at 6 s, a step at 16 s, the sound never silent between.
- **The same samples, slower.** `tools/vid/sndrate.py` - the ten strongest spectral peaks of 6D in the capture and in
  Ymir's sound: 42.93 / 335.96 Hz, 85.85 / 672.00, 67.15 / 525.65 ... every pair at **7.826-7.828**. V17's capture
  against Ymir the same way: 1.0001.
- **Both sample rates by the same factor.** 6D is a 7,348 Hz effect (SCSP OCT -3, FNS 341). The demo's tonal effect is
  an 11,025 Hz one (OCT -2, FNS 0): a tone at 5,264 Hz and its image at 5,762 (sum: 11,026) in V17's capture, 671.3
  and 735.0 Hz (sum: 1,406.3) in V18's - 7.841. No pair of pitch register values gives both.
- **Nothing above 2.8 kHz** in V18's capture (a drop of two decades between 2,650 and 3,000 Hz to the recording's
  floor; V17's reaches past 10 kHz). 44,100 / 7.83 = 5,632 Hz: its half is 2,816.
- **The factor moves.** 7.827 at 46-52 s of the capture (6D), 7.846 at 80-86 s, 7.854 at 96-101 s (the 11,025 Hz
  effect's tone and image, their sum): the sound 0.33 % slower again in 50 s. V17's capture holds 1.0001.

So: the SCSP made its samples at about 5,630 a second, not 44,100, and the rate was sinking. The CD audio goes
through the SCSP's EXTS input and its mixer; at that rate it is seven samples of eight dropped, which is what the
owner hears in play (this capture has no song in it).

## 2. What was checked in the program

- `tools/game/sat/snd.c`: no change from V17 (`b876f46`) to V18 (`9fbd4f7`). SND.BIN: the same file (md5 `011552f2...`,
  483,936 bytes). The ISO has every file. The two kits' cue sheets differ only in where track 2 starts (33 frames).
- The sound commands the translated program sends (a log in `snd.c`, `tools/ymir/pgrun.py` writes `snd_<name>.txt`)
  against MAME's (`tools/snd/cmdlog.lua`, a tap on I/O port 0): the attract mode's first 523 equal, one for one.
- Ymir's sound of the V17 kit and of the V18 kit, 4,300 frames: the same effects, the same spectra.
- V18 asks for G3.BIN, which the V18 pack does not have: Jo finds no such name and sends the CD block nothing.
- What V18 changed at run time outside the translated code: the tiles' index read from VDP1 VRAM, G.BIN's place in the
  cart, satconv's letting go of cells, the menu and the save. None writes the SCSP or the CD block.

## 3. What the manuals say of the clock

- SCSP User's Manual: "SOUND LSI SCSP (Operating frequency 22.5792MHz)", the 68000 at half of it. No register of the
  SCSP sets the sample rate; the timers and the pitch are all counted in samples.
- SMPC User's Manual: the PLL makes "all of the clock types (CPU, system control, image draw/display, sound, etc.)";
  the clock change (320 / 352) is the only clock command, and it resets VDP1, VDP2, SCU and SCSP - the game would not
  have gone on.
- Where the sound clock comes from on the board is not in the manuals in Saturn_BootCamp. One forum post (not checked
  against a schematic) has it made from the CD unit's 33 MHz. If that is so, with a Fenrir in the drive's place the
  reference is the Fenrir's, and a clock that sits at an eighth and drifts is a PLL without its reference. **An
  inference, not a finding.**

## 4. Not known, and what would tell

- Whether it is this build or that run: **V17 started again on the same console, the same card.** V17 right and V18
  wrong, twice each: something V18 does reaches the clock, and the place to look is its traffic with the CD block.
  Both wrong, or V18 right the next time: the console's side (the Fenrir, its cable, the power).
- V19's figure (section 5) on the loading screen, and on the CREDITS page after the sound has gone wrong.

**The owner, 6 Dec 11:58: "I restarted the Saturn and tested V18 again. This time the audio is ok."** The same disc
image, the same card, the same program: right after a restart. So it was that run, not the build - the console's side
(the sound clock's source, section 3), one occurrence. What set it off is not known; V17 was not tried in the bad
state. If it comes back: V19's loading line and CREDITS page say whether the clock was wrong from the load or went
wrong later, and a restart puts it right.

## 5. V19: the SCSP's sample clock, measured and shown

`snd.c`. The SCSP's timer A counts samples; its overflow is bit 6 of MCIPD whatever MCIEB allows (the manual, 4.3) -
no interrupt is asked for.

- **At the load** (`gm_snd_clock`, the master, after `gm_snd_init`): two periods of 4,096 samples against the master's
  FRT (clock / 128; 209,954 ticks a second in the 320-pixel modes), 0.3 s. The loading screen's fourth line reads
  `SOUND CLOCK 44100`. Outside 44,100 +- 2 %: `SOUND CLOCK WRONG: 44100 EXPECTED`, held 10 s for a
  photograph. No overflow in 7 s: 0.
- **While the game runs** (`gm_snd_service`, the slave): 8 periods of 32,768 samples timed in blanks (355.6 at
  44,100 Hz: +- 0.3 %, more when the slave is late), from the game's blank 300 on.
- **The menu's CREDITS page**: `SND <at the load> NOW <the slave's last count> BAD <its counts off by over a tenth>`.
- In Ymir (8,000 frames, the menu opened): 44,145 at the load, the slave's counts 43,931-44,303, BAD 0. The
  console's figure can be 0.4 % up (a timer period of 255 or 256 counts: not known).

V19 also has what the repository had past the V18 kit (docs/37 section 9: satconv's `pclean`, `gm_conv_hist`) and the
sound command log. In the console model 56.8 game frames a second over 14,000 frames of the attract mode (V18: 56.9).
Kit `work_claude\game_v19` (`build\game.iso` md5 `5f834be4...`).

## 6. Tools

- `tools/vid/sndrate.py <capture.wav> <from> <to> <reference.wav> <from> <to>`: section 1's pairs.
- `tools/snd/cmdlog.lua` (`CMD_OUT=<file> CMD_END=<frame>`, `PLAY=` as gamelog.lua): MAME's sound commands with their
  frames; `pgrun.py` prints the Saturn build's count and writes them, and the sound clock's three figures.
- **A console capture's sound is to be compared with Ymir's by `sndrate.py` before the code is searched**: an hour went
  into the program before the capture's own figures were taken.
