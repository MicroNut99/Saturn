# 19 - the picture every frame: game build V2 (4 Dec 2026)

Game V1 (docs/18) drew one picture in three: the slave SH-2 converted the whole of the M92's maps every frame. This
round makes the slave do only what changed. Kit `S:\!\Saturn\work_claude\game_v2\` (`game.cue` / `game.bin`: game
data, never committed; `ymir_title.png`).

## 1. What changed (`tools/pic/satconv.c`, `tools/game/sat/main.c`)

- **Names made again only where the M92's map entry changed** (`src[]`, the M92's word each name was made from):
  the tile cells are kept by reference counts, not by the frame that used them.
- **A row looked at only when its look changed**: each map row keeps the columns shown, its VRAM base and two
  checksums of those entries (a sum and a rotate-xor); the same look - the row is not gone through. A new look (scroll
  past a column, another base, an entry changed) goes through the row entry by entry against `src[]`.
- **Only the 41 columns shown** from the lines' left edge (all 64 when the lines of a map have different X).
- The sprites' list ordered by layer in one pass (was eight); a small direct table code -> cell (1,024 places, checked
  by the cell's own key) before the cache's hash table.
- The hash table (tiles and sprites, 8,192 places) and `src[]` in memory the program does not use: the table in the
  cart after `G.BIN` (0x027E0000), `src[]` in the V33's unused C0000-CFFFF and the copy of page E (E0000-EFFFF, page E
  itself is in RAM-H) in the low work RAM.
- The slave purges its cache once a frame and reads the V33's memory through it (was cache-through).
- `SC_TCELLS` 4,096 (VDP2 VRAM's 128 KB).

On the PC (`m92ref M92_SAT=1 M92_SRC=1`): all 12 windows x 6 frames still 0 pixels off.

Note: the checksums make "the same row" a likelihood, not a certainty: one changed entry always changes the sum;
two entries changing so that both checksums stay the same is possible in principle. If the console ever shows a tile
stuck from a previous scene for a while, this is the first place to look.

## 2. In Ymir, the console model on (`YMIR_T`, docs/10), 9,000 frames

| | V1 | V2 |
|---|---|---|
| pictures / M92 frames | 3,571 / 7,144 (Ymir default timing: 2,556 of 7,135) | **6,908 / 7,144** |
| convert, cycles (a busy frame) | 960 k (Ymir default) / 496 k | **336 k** |
| of which: layers 0-3 | 110 k each | 61 k / 6 k / 61 k / 61 k |
| sprites | 146 k | 131 k (list scan 24 k, the pieces 99 k) |
| upload (in the vblank) | 37 k | 36 k |

A frame at 320 pixels is ~447 k cycles: convert + upload now fit in one. The pictures missed are those where the
master's frame came late (scene changes, the boot).

The sprites' cost is not in the cache's tables (the direct table changed nothing measurable): ~250 list entries and
~700 pieces a frame at ~100 cycles each. The layers' 61 k is mostly reading the V33's VRAM rows from the low work RAM
(about 11 cache lines a row, ~32 rows). Both are next if the console needs it.

## 3. What is known to be missing

- Sound: none.
- No double buffering: names and cells are written while the picture shows (only what changed now, so far less
  tearing than V1; the scroll and the VDP1 list go in the vblank).
- The console: game V1 not reported yet; V2 is the one to try.

## 4. Next

1. The console: game V2 (photos or a video of the title and the demo).
2. The PC check (docs/17) to the end of MAME's run.
3. The sound.
