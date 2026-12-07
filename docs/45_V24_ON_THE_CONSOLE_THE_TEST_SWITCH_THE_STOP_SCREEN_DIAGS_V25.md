# 45 - V24 on the console: the test switch, the stop at a piece; SCREEN DIAGS; V25

7 Dec 2026. The owner, two captures of V24: `2026-12-06_23-47-40.mp4` ("v24 test results": Area 5, Inside of Ruins,
from its start to its boss, stopping at the CREDITS page eleven times) and `2026-12-06_23-55-46.mp4` ("game crashed at
end of level and game": the stop report).

## 1. The ruins: the test switch

The CREDITS page's figures (`PIC L S U`: the slave a picture, thousands of cycles, the last 64 pictures):

| stop | L | S | U | the stretch before it |
|---|---|---|---|---|
| 0:08 | 79 | 11 | 43 | the clouds |
| 0:22 | 275 | 51 | 35 | into the ruins, 22-47 pictures a second |
| 0:48 | 155 | 44 | 27 | the platforms and blue flames (**test 2**, below) |
| 1:10 | 175 | 46 | 47 | the octagon room, 53-60 |
| 2:11-4:13 | 117-175 | 28-92 | 34-54 | the rest of the area and its boss, mostly 55-60 |

The platforms stretch ran at exactly 30 pictures a second from 0:32 (a new picture every second frame, not one
missed). **The owner left the CREDITS page at 0:24 with `X - TEST 2` on it**: X cycles main.c's `gm_test`, and test 2
converts only the even frames (docs/32). The page's own counts agree - 1,054 game frames, 527 pictures between the
two stops. So 0:25-0:44 says nothing about the ruins. The stops at 0:52 and later showed TEST 3, 0 and 1 as well.

**X no longer does anything on the CREDITS page** (menu.c); `gm_test` stays 0.

What the capture does say (test 0): the way into the ruins at 22-47 pictures a second with L 275 k - the console's
layers 1.4 x the model's there (201 k, the full-game run below); the octagon room and the rest of the area 55-60.
The console's L elsewhere in the area (150-175 k) is near the model's (168-189 k): not 2.2 x, as assumed since docs/39.

The owner's V22 capture `2026-12-06_20-07-37.mp4` (no CREDITS page before 0:52): 0:02-0:50 38-50 pictures a second,
one frame in three or four repeated, irregular; 0:58-1:03 40 (a repeat every third frame). That is the stutter.

**MAME has no slowdown there**: `tools/game/plays/play_end.lua` + `tools/game/frz.lua` (the sprite RAM's sum a frame):
area byte 4 in play from MAME's frame 40,135, a new sprite RAM every frame to the boss's death at ~50,400.

## 2. The model's figures for the platforms

Ymir, `fullpad.py` (the emulator plays the whole game), `-DSC_LPROF -DLPROF_FROM=40950 -DSC_DBGN` (blanks 40,950-41,796,
the platforms and blue flames): 222 k cycles a picture (convert), upload 24 k, layers 189 k; **NBG1 (PF2) 127 k:
14 rows gone through, 215 entries, 92 changed a picture** - the game rewrites the flames' map entries every frame -
1.2 new tile cells. A changed name (all layers, with the timer's own cost): the old cell let go 22 k, the new one found
19 k, the name word 7 k, put in the list 11 k. 58 pictures a second in the model.

`main.c` `gm_lprof` has four more words for `-DSC_DBGN` (pgrun.py: "a changed name").

## 3. The stop: a piece of the cart wrong after its repair

The report (V24; its "V19" a stale string, now `GM_VER`): EXCEPTION vector 4 at `gm_pg_fatal` + 8 (its `.word 0xfffd`,
on purpose), PR in `pg_tick`; R4 = 1, R5 = 0x000AF804 - `pg.c rd_piece`: a piece at that offset of COLD.BIN in the cart
read three times with wrong sums, repaired from the disc (the master's PC at the last blank was in `jo_cd_command`),
and still wrong, or the read failed. (`MEM CHANGED 000D0604`: the program's 64 KB sums include the veneers pg.c
patches - not a fault, since V16. `CELL BAD 0068`: cells whose source read twice differed.)

The first capture's CREDITS pages: `CART` - the cart's 4 KB blocks not as loaded - 3 at 0:08, 0x16 at 4:13;
`R 06 CD 03` at 4:13 - three repairs during the boss. **The cart's contents change during play on this console;
what changes them is not known** (no code runs from the cart, every read and CD command holds the A-bus lock).

Done (`tools/v33/pg.c`, `PG_DISC`; `pgs.c gm_disc_read`): **a piece - or a block of the resume table - still wrong
after its repair is read from COLD.BIN on the disc straight into RAM**, three tries, before `PG_FATAL`. Counted in
`pg_stat.disc`, `gm_disc_reads` (pgrun.py).

Tests in Ymir (`menu.c -DREPAIR_TEST=<blank>`: a bit of 16 longs of COLD.BIN in the cart flipped at that blank;
`pgs.c -DREPAIR_TEST_NOFIX`: the repair writes nothing and says done):
- `REPAIR_TEST=5000`: 2 repairs, the game goes on (the repair path works in the emulator);
- `REPAIR_TEST=5000 REPAIR_TEST_NOFIX`: 1 repair, 1 piece read from the disc into RAM, the game goes on.

## 4. SCREEN DIAGS, two lines

Options, SCREEN DIAGS (on by default; docs/44's first line): each second,
- `P` pictures, `G` the game's frames, `L S U` the slave a picture (layers, sprites with the VDP1 list, upload), `W`
  the slowest picture, `F` V33 instructions on the fallback;
- `X` the slave waiting for the master's next frame, `C` the frame taken to the layers' start (the sprite copy), `B`
  waiting for the blank, `O` the sound, the colours, a kept VDP2 part between pictures - all thousands of cycles a
  picture: **L + S + U + X + C + B + O is the whole second** (447 x 60 / P); `Z` uploads that ended outside the blank.

In Ymir (area 1): `P60 G60 L62 S68 U23 ... X10 C9 B266 O9` = 447.

## 5. V25

Kit `work_claude\game_v25` (`GM_VER` 25, coverage `game2k`, pack `gamecd10`; `build\game.iso` md5 `348c11ae...`):
sections 1, 3, 4. Model, `fullpad` 14,000 frames: 55.0 game frames a second, `vbad` 0, no picture short of a cell.
The fallback ran 69,947 instructions there (the same run before the pg.c change: 23,116; the cache 2.3 KB smaller -
the diagnostics' code - two more cache collections): watch `F`.

**What it will not do:** the ruins' speed is not changed. Waiting for the console: a play of Area 5 with SCREEN DIAGS
on and the menu not opened - which of X, C, B, O is long on the console.

## 6. Tools

- `tools/game/plays/play_end.lua` + `tools/game/frz.lua` together (a script that `dofile`s both): where MAME's own
  game slows down, by area.
- `menu.c -DREPAIR_TEST=<blank>`, `pgs.c -DREPAIR_TEST_NOFIX`.
- A capture's pictures: a scratch `dif.py` (8 x 8 blocks changed frame to frame at half resolution) shows a repeat
  as `.` - the pattern says more than a count a second (test 2's strict alternation).
