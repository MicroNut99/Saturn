# 22 - V4 on the console, game build V5 (4 Dec 2026)

## 1. V4 on the console (the owner's video, 4 Dec)

Boot, title, the menu (INFINITE LIVES and INVULNERABLE set), a coin, AREA 1 and play: "Felt good". Wrong:

| What | Why (found against MAME) | V5 |
|---|---|---|
| no audio at all | the SCSP's 68000 was left stopped (SMPC SNDOFF) | kept in an idle loop of its own (`bra.s *`), as Jo Engine does on the console; the effects above it (`snd.c` `FX_BASE` 0x1000) - **not yet heard** |
| the title: blue / yellow bands behind the logo | PF2 is disabled by the game (port 9Ah bit 4) after the flash; satconv marked its lines off, but the upload kept every NBG on, so the Saturn showed PF2's old map | a layer with no line on is switched off (BGON), one with some lines off is hidden there by a line window (W0 / W1, tables at VDP2 VRAM 0x63000 / 0x64000) |
| after START: stars, no two ships, no speed lines | the graphics pack held only what step 1's run drew (`play_inputs.lua` fires, which skips the intro) | the pack made from three runs (below) |
| a freeze ~17 s into Area 1 | not found (Ymir plays on to the continue screen) | the stop report (below) |

## 2. MAME as the check

- `rtwork/mref/shots.lua`: MAME's pictures at set frames with a coin and a start; `cs.lua`: a coin at 600, START at 700,
  nothing else (the two-ship intro is not skipped). `capture.lua` windows of the title (700, 1000, 1300) and of the
  intro (760-940): `m92ref M92_SAT=1 M92_GPACK=` with the new pack, 0 pixels off there and in the 12 windows.
- `gamelog.lua` with `cs.lua` (`glog3`): the PC check (`ghost`) equals MAME through the intro to frame 1,200 (then
  ghost's own play_inputs pokes part it).

## 3. The graphics pack (`pack_game.py`, RTG2)

`gfxuse.lua` over step 1's run (every 4 frames, all VRAM bases), `cs.lua`'s start (every 2 frames, 9,000 frames: the
intro, game over, continue) and 21,000 frames of the attract mode: 2,363 sprite codes more than before. The direct
indexes (65,536 + 32,768 entries, 192 KB) no longer fitted in the cart: codes are now found by a bitmap and the count of
set bits before each 32 (tiles in code order, no sharing: 37,055 tiles; sprites shared, a code -> sprite map).

| | where |
|---|---|
| G.BIN 2,358,612 bytes: tile bitmap / ranks, tiles, packed sprites | cart 0x025B0000 |
| G2.BIN 101,212 bytes: sprite bitmap / ranks / map / offsets | VDP2 VRAM 0x65000 |
| satconv's hash keys (32 KB) | cart 0x027F8000 |
| its cells (16 KB) | RAM-H |
| the resume entries' hash (64 KB, `V33_HRES_AT`) | VDP2 VRAM 0x20000 (free above the tile cells) |

## 4. Also in V5

- The colours: the palette uploaded as it is at the upload (MAME shows a frame's pens with the palette after the next
  frame - `m92ref`'s rule); its 128 cache lines purged one by one first (read without the cache: 60 k cycles more a
  picture, half the pictures lost).
- The intro's engine glow flickers at 30 Hz, as in MAME (the game writes it bright and black in turn).
- The stop report: if the master or the slave stands 3 s, a page - where each CPU is, the V33's PS:IP and SP, the
  frames, pictures, blanks, the fallback's count, entry and longest run, the last sound command, the save's state.
  **A photograph of it is the console's report.**
- m92m: the sound CPU answers 00h and 13h in turn, one each 20h (MAME's whole run); `ghost_build.sh`; the whole PC check
  equals MAME (154,762 interrupts, 0 vectors, reads or writes off).
- Jo's VDP1 command buffers at 64 (44 KB of RAM-H back); 53 more functions in RAM-H (`hot_v5.txt`, from a whole-run
  call profile): ~1 % of the master's frame.
- Tools: ymir_run `YMIR_PROF` (+ `tools/ymir/prof.py`), the master's spare time (`gm_spare`), `GM_FBLOG`.

## 5. In Ymir (console model, coin, start, fire and the stick)

The title fades to black as MAME's; the intro with the two ships and the speed lines; play to the continue screen;
4,738 pictures of 5,647 M92 frames; the master 25 % spare in play.

## 6. Kit

`S:\!\Saturn\work_claude\game_v5\` (`game.cue` / `game.bin` with the songs). To hear: the music after the coin, the
effects; to see: the title, the intro; if it stops, the report page.
