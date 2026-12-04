# 18 - the game on the Saturn: game build V1 (4 Dec 2026)

The first build of the game itself, not a test window: the V33 program from its reset on the master SH-2, the picture
on the slave SH-2, the pad. In Ymir it boots (RAM test, ROM test), shows the title and INSERT COIN, and plays the
attract demo of area 1: the ship, the enemies, the status bar, the parallax. Kit `S:\!\Saturn\work_claude\game_v1\`
(`game.cue` / `game.bin`: game data, never committed).

(`ymir_attract.png` in the kit is Ymir's picture of the demo; no picture here - game data.)

## 1. What runs where

| | |
|---|---|
| master SH-2 | the translated program (`shgen.py`'s game build of the whole game's coverage `game2`, docs/17: 28,936 instructions, 1,900 functions; the 530 functions the 12 test windows run in RAM-H, 586 KB; the rest in the cart, `--hot`), `m92m.c` (the board), `glue.c` |
| slave SH-2 | `satconv.c` each frame the master hands over, the VDP1 commands, colour RAM, line tables (`main.c`) |
| RAM-H | the program (Jo Engine, the hot code, the runtime), page E of the V33's memory (64 KB) |
| low work RAM | the V33's 1 MB (`PRG.BIN`: the program ROM, swapped words); in its unused holes satconv's hash tables (C0000, E0000, F0000) |
| cart (4 MB) | `COLD.BIN` at 0x02400000 (1.76 MB: cold code, resume entries, the dispatcher's tables, MAME's core in C), `G.BIN` at 0x025B0000 (2.27 MB), the resume hash table at 0x027F0000 |

## 2. New this round

- **`pack_game.py`**: `PRG.BIN` and `G.BIN`. The graphics the whole game uses (`gfxuse.lua`, now all four VRAM bases
  every 4 frames and the sprites every frame), each tile and sprite once; sprite cells packed (a 32-bit mask of their
  non-zero bytes per quarter, then those bytes): 1,580 KB -> 1,000 KB. On the PC the pack draws the 12 windows as MAME
  where its list holds their codes (`m92ref M92_GPACK=`; with every code: 0 pixels off).
- **`satconv.c` writes the cells and the maps where the VDPs read them** (pointers the caller gives; VRAM on the
  Saturn): no RAM copy, no upload of 512 KB of cells a frame. The replay disc (docs/16) rebuilt this way: still 0 pixels
  off in Ymir in all 12 windows.
- **`shgen.py --hot <list>`**: those functions in `.text`, the rest in `.text.cold`; `build.sh` links `.cold.*` at the
  cart and `conv.sh` takes it out of the program file into `COLD.BIN`.
- **The interrupts in real time** (`glue.c`): the Saturn's VBLANK-IN asks for the M92's (once the program has set its
  interrupt controller); the program takes it at its next interrupt point or its wait loop; raster and sound interrupts
  come at the wait loop (`m92m_wait`); at each vblank given the frame's raster parts go to the slave.
- **Code the translation lacks runs on MAME's core in C** (`v33c.c`), every instruction an interrupt point there too,
  and a call it makes runs to its return (docs/17).
- `rt_run.c`: the resume entries' table of its own size and place (18,000 entries: `V33_HRES_BITS`, `V33_HRES_AT`).
- The pad: A / C fire, B force, START start, X / Y / Z a coin.

## 3. In Ymir (9,000 frames, the console model off)

- 7,368 Saturn frames after the files are read: 7,135 M92 frames run - the program keeps up with the arcade's 60 Hz in
  the boot, the title and the demo.
- 2,556 pictures drawn: the slave converts and uploads about one frame in three (each upload waits for a VBLANK; nothing
  of the picture is optimised yet).
- 2.3 M instructions on MAME's core over the run (code the coverage still lacks).

## 4. What is known to be missing

- Sound: none yet (the sound CPU's answers are modelled, docs/17).
- The picture is converted while the master changes VRAM and shown while it is written (no double buffering): tearing.
- One picture in three.
- The console: not tried. The 13 % over budget of the busiest frames (docs/13) still stands.

## 5. Next

1. The console: game V1 on the owner's Saturn.
2. The picture every frame on the slave (only what changed: the maps' rows, the cells; double-buffered VDP1 lists).
3. The PC check of docs/17 to the end of the run; the coverage made whole.
4. The sound.
