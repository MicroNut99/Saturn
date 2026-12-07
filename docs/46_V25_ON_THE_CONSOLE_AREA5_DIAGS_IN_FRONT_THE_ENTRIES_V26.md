# 46 - V25 on the console in Area 5; SCREEN DIAGS in front; a row's entries in two small functions; V26

7 Dec 2026. The owner's captures of V25: `2026-12-07_09-53-08.mp4` (Area 5, Inside of Ruins, played with SCREEN DIAGS
on) and `2026-12-07_09-55-54.mp4` (the last area: "sometimes the very end boss's shield doesn't display correctly
@3:00"). His words: the figures were behind the graphics 60 % of the time.

## 1. Area 5 on V25 (the console)

New pictures a second (a scratch `dif.py`: 8 x 8 blocks changed frame to frame), 09-53-08: **55-60 through most of the
area, the stone platforms included** (his V22 capture 20-07-37 there: 38-50). Two stretches lower: 0:50-1:00 (47-54)
and 1:58-2:06 (54-58). SCREEN DIAGS where readable:

| where | P | L | S | U | B | Z |
|---|---|---|---|---|---|---|
| at 60 | 59-60 | 78-180 | 11-56 | 44-56 | 160-275 | 35-60 |
| 0:50-1:00 | 47-54 | 205-290 | 55-70 | 47-49 | 130-180 | ~20-35 |

- L (the layers) 205-290 k where the pictures drop: some pictures pass a frame (W 557-799).
- **U is 44-56 k on the console, twice the model's (22-24 k), and Z - uploads that ended outside the blank - is 35-60
  every second**: the upload runs past the blank on the console almost every picture. Not changed yet.

## 2. SCREEN DIAGS in front

The text is RGB sprite pixels (SPCLMD); an RGB pixel takes sprite priority register 0, which was the game's normal
sprites' (2) - under NBG2 (4) and the special-priority characters. Now register 0 is 5 (over everything, as register 1
was) and register 1 is 2: satconv sets bit 14 of a sprite's colour word for a normal sprite (the M92's priority bit
inverted), `o->sprio` swapped to match, the menu's boxes on register 0 (`main.c` PRISA `0x0205`, `menu.c`). Ymir: the
figures on a black box over every layer; demos 1-2 against MAME 60 pictures, the differences a colour step in the
fade (as before) and sprites a frame apart.

## 3. A row's entries (`satconv.c`)

A profile by cycles of the slave in the model (new: `ymir_run YMIR_PROF_CYC=1` - Ymir's `ISH2Tracer::InstructionCycles`,
a local change to the Ymir checkout - and a scratch `hot2.py`), Area 5's platforms, 600 frames: the slave idle half
the time there in the model; layer() 66 k cycles a frame, the changed entries 37 k, going through entries 23 k, the
name list 9 k, the colours 16 k, the sprites 29 k. **Most of the entries' cycles are loads that miss the cache**: the
row and `src` are in the low work RAM (60 cycles a line).

Done:
- `row_scan` / `row_chg` / `name_make`: the entries in two small functions (the loop's values in registers - in
  layer() an entry gone through was ~40 instructions, most of them spills);
- the table of the last tile keys as key and cell side by side (one line a look), its hit inline in `tile_cell` and
  `name_drop` (`tfind_q`);
- `SC_YIELD` at every 8th name made again.

Model, Area 5 (`-DSC_LPROF -DLPROF_FROM=40950`, `fullpad` to 43,950): layers 164 -> 150 k a picture, NBG1 104 -> 98 k;
by 600 blanks 40,800: 246 -> 239 k, 41,400: 212 -> 196 k. ~8 %: the rest is memory. PC: 12 windows, 23,700 + 13,200
frames 0 pixels off. Ymir `fullpad` 44,200 frames: vbad 0, no picture short of a cell, no 64-blank span under 50.

## 4. The last boss

MAME (`play_end.lua` + a scratch `snap.lua`: snapshots every frame from 61,900): the boss's shield and the wall turning
lavender is the board's own. **While it charges, a tall bar of colour stands over the shield on every second frame
on the board; on the console (09-55-54, 3:14) it shows on 2 frames in 36, at ~60 pictures a second.** Not found yet.

## 5. V26

Kit `work_claude\game_v26` (`GM_VER` 26; `build\game.iso` md5 `f9da2378...`): sections 2-3. **What it will not do:**
the two lower stretches of Area 5 will be lower still, not gone; the upload's overrun; the boss's bar.
