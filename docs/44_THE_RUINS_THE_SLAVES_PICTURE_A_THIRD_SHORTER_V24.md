# 44 - The ruins: the slave's picture 45 % shorter (the lines, the rows, the sprite list); V24

6 Dec 2026, late. The owner: "continue working on fixing the ruins" (after docs/43's handoff; this round is Claude Opus 5.5's).
V24 has not been on the console. V23 has not either.

## 1. What a ruins picture cost

The owner's second capture of the ruins (`20-07-37`, V22): 37-48 new pictures a second all through area 5 (`fps.py`:
mean 41.9). A new test build measures the slave by part over the ruins' demo (`EXTRA="-DSC_LPROF -DLPROF_FROM=15400"`,
`pgrun.py 19700`: 2,145 pictures, gm_vbl 15,400-17,545):

| | V23 | V24 |
|---|---|---|
| the sprite snapshot's copy (before the conversion) | 25 k | 5 k |
| layers: the lines (4 layers) | 56 k | 12 k |
| layers: the names | 59 k | 37 k |
| sprites: the list | 16 k | 7 k |
| sprites: cells and commands | 41 k | 33 k |
| VDP1 list | 6 k | 6 k |
| upload | 29 k | 22 k |
| **the slave a picture** | **~243 k** | **~132 k** |

Cycles in the console model; a frame is 447 k. docs/43 put the console at about 2.2 times the model for the slave:
**~535 k on the console in V23 - over a frame, as the capture shows - and ~290 k in V24.** That ratio is an estimate;
the CREDITS page's new `PIC` line measures it (section 4).

Over whole runs (the model): the attract mode's mean conversion 180 k -> 98 k cycles, a played game with the cheats
(`late.sh`) 179 k -> 92 k; pictures over 196 k cycles in 14,000 frames of the attract mode 2,236 -> 578.

## 2. What was changed

1. **The lines (`SC_LAZY_LINES`, `satconv.c layer`, `main.c upload`).** Every layer's 224-line table `line[]` was
   cleared and written each picture - ~1,100 stores a layer, and the SH-2's cache writes through: each a write to RAM-H.
   Now only the raster parts are kept (`lpart`: first line, last line, map, X, Y - at most 8); `line[]` is written only
   for rowscroll (the title's logo) or parts out of order (`lfill`). `upload()` writes the VDP2 line tables and NBG2's
   split from the parts; a line in no part is hidden (BGON / the line windows, as before) and its words are left.
   `sc_fill_lines()` makes `line[]` from the parts for the PC's `m92ref`.
2. **The rows (`satconv.c`).** A tight first loop picks the rows to visit: a row the master's counts say is as it was,
   at the same columns, and not the re-read row, is not visited. Up to V23 each of a layer's ~30 rows came into the big
   loop and cost ~300 cycles there before it was let go (20 k a picture saved).
3. **The re-read row** (one row read whole however the counts stand, to catch a missed write - docs/27): one layer's a
   picture, in turn, not each layer's. A missed write is found within 256 pictures, not 64. None has ever been seen
   (`vbad` 0 in every run).
4. **The sprite list.** The game parks unused entries above or below the screen. The master's snapshot (`glue.c
   commit`) now holds only the entries with a row on the screen - ~140 words, not 1,024 written past the cache to
   RAM-L each frame (the master's time too); the slave copies those (`spr->spr >> 16` words) and satconv's list makes
   the same test. When all sprites are in one layer the sort is not made.

## 3. Checks

- PC (`m92ref M92_SAT=1 M92_SRC=1`, satconv with `-DSC_LAZY_LINES`): 0 pixels off in the 12 windows and in 23,700 +
  13,200 frames (`M92_NOPIC=1`).
- Ymir, demos 1-2 against MAME (`shots.sh` + `shotcmp.py`, 300 pictures): 131 equal (V21: 132), 84 over 3,000 pixels
  (93), none over 10,000 (1).
- Ymir, the ruins' room against MAME's frames 14,900-17,519 (`rtwork/frz/room5`; a scratch `roomcmp.py`): 37 of 87
  equal, 20 over 3,000, none over 10,000 - the gates' colours (the board's own flicker, docs/39) and sprites a frame
  apart; the layers equal. V23 was not shot on the same frames (its disc image is not in the container).
- Model: attract 57.6 game frames a second (V23 57.7), `late.sh` 57.0, `vbad` 0, no picture short of a cell.

## 4. V24

Kit `work_claude\game_v24` (`GM_VER` 24, coverage `game2k`, pack `gamecd10`; `build\game.iso` md5 `5ed76a52...`):
sections 2-3, **3 lives the default again** (the owner: "Just like the arcade"; CONTINUE on, AUTOFIRE on; a saved record
keeps its own), and the CREDITS page's **`PIC L nn S nn U nn`** - the slave's time a picture over the last 64: layers,
sprites (with the VDP1 list), upload, in thousands of cycles; a frame is 447. Opened in the ruins it gives the
console's own figures. PORTED BY and SND moved up a line for it.

**What it will not do:** the once-a-second strip picture (docs/42) is shorter, not gone; the game itself (the master)
is not faster (the room at 88 %, docs/39, is not explained); the Inner Caves stall is the same.

Waiting for the console: the ruins' speed (a capture), the CREDITS page in the ruins (`PIC`, `SPEED`, `FB`), and the
V23 points (the initials' keys, INVULNERABLE).

## 5. Tools

- `-DSC_LPROF -DLPROF_FROM=<blank>` (satconv + main.c) and `pgrun.py`: the slave a picture by part, a layer's lines /
  names / purge and its rows needed / gone through / entries, the sprites' parts, the copy before.

## 6. A name corrected

The scene docs/39-42 call "the volcano" and "area 3's demo" is **the Inner Caves** (the owner, 6 Dec 23:06). The
game's area byte (E21D7) reads 3 in that demo; the area the owner plays as Area 3 is Tropical Forest. The areas are
named here by the game's title cards from now on.

