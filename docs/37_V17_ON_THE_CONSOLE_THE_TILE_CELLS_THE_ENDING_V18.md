# 37. V17 on the console: the tile cells, the ending, the cheats; V18: the code smaller and faster

6 Dec 2026, 00:20. The owner played V17 (docs/36) through all six areas on the Saturn and sent twelve captures:
**"looks and plays a bit better. There are still glitches, and red screens, and slow downs. No crashes tho. The
credits run at a very slow speed."** Then, with a thirteenth: **"invincibility doesnt work."** At 02:07: **"continue
optimizing the code for better fps."**

V18 is in `work_claude\game_v18` (`game.cue` + `game.bin`; `build\game.iso` md5 `83a99ddd74820d530f1fdbf58b91b2d0`).

## 1. What the captures show

| what | where | what it is |
|---|---|---|
| black blocks cut out of the battleships, flat light-blue blocks | area 1, from ~30 s into the game (`23-49-31`) | section 2 |
| the red screen, twice | at the start of an area (`23-56-10` 165 s, `00-02-18` 2.5 s) | section 2: `WHY 4`, the master idle, the slave converting - no CPU stopped |
| a flat orange rectangle with red and green blobs after the first red screen, for 10 s | area 3's first screen | section 2 |
| 37-44 pictures a second for 20 s | area 1 (`23-49-31`, 70-90 s) | section 2 |
| the ending at 15 pictures a second, throughout | `00-11-43` | section 3 |
| one-second "stalls" in areas 2-5 | | the game's own CONTINUE screens (a still picture): not a fault |
| the rest of the play | areas 2-6 | 55-60 new pictures a second (`tools/vid/fps.py`) |

The CREDITS page was in the thirteenth capture, twice. It reads: `PG 01FD7 1B90 G 03C R 06 CD 03/0` - 8,151 pieces
brought into RAM (7 MB), the cache gone through 60 times, **6 reads of the cart made again, 3 pieces read again from
the CD, none of them bad**; `CELL BAD` 7 (a graphics read of the cart not the same twice); `CART 0010` - 16 of the
cart's 4 KB blocks not as loaded (a single read: part of it may be reads, not contents); `FB 0041ED86 L 1AAAED` - 4.3
million instructions on the fallback, the longest run 1.7 million (the ending). So the console's reads of the cart do
go wrong now and then, and V16's checks catch them and put them right (docs/35).

## 2. The tile cells were held by names nobody sees

**The cause.** satconv keeps 4,095 cells of VDP2 for tiles and counts, for each cell, the names that use it (docs/19).
A name gave its cell back only when satconv next converted that place of the map with another tile in it. But it
converts only what a picture shows: the rows its lines show, 41 columns from the lines' left edge. A column that had
scrolled off, a row off the screen, a map no longer used - their names kept their cells for as long as the game
left that place of the map alone. Over the attract mode and a minute of play every cell was held.

Then, for each new tile:

- no cell: the name got the blank cell **and was marked as done** - a hole in the picture until the game next wrote
  that place (the black blocks; on the opaque back layer, colour 0 of the tile's palette: the flat blue and orange);
- the search for a free cell went through all 4,096 - about 5 ms a time on the console. A new area's first screen
  has 1,000-1,700 new tiles: one picture took over 3 s. That is the red screen: the master's blank reports "no
  picture for 3 s while frames go on" (docs/32). Nothing had stopped. The orange rectangle after it is that first
  screen's holes.

**Shown on the PC.** `tools/pic/capture.lua` now takes a long window without MAME's pictures (`CAP_NOPIC=1`, the
play's pokes kept: `CAP_POKE=1`), `m92ref M92_NOPIC=1` compares satconv's picture with its own (which is MAME's,
docs/14) and prints the cells held. satconv built as the Saturn's (`-DSC_NAME_PUT`: a cell let go is free two
pictures later, docs/33):

| MAME's run | V17's satconv | V18's |
|---|---|---|
| area 1 from frame 1,300 and into area 2, 13,200 frames (`play_inputs.lua`) | 0 pixels off; at most 2,688 cells held | 0 off; 1,941 |
| the attract mode, 21,500 frames, no input | 0 off; **3,607 held** | 0 off; 1,908 |
| **the attract mode for 2.5 minutes, then a game** (`plays/play_late.lua`), 23,700 frames | **no cell from the 26th second of the game; 3,826 frames with holes** (27 million pixels), for 88 s; 4,095 held | **0 pixels off in all 23,700 frames; 1,926 held** |

The third row is what a player does, and what no test of mine had done: the Ymir runs either watched the attract
mode or put the coin in at once.

**The cure** (`tools/pic/satconv.c`):

- The names a picture does not show give their cells back: a row a layer a picture, in turn (64 pictures for a
  whole map); a row let go is converted again when it is next shown. In the picture after one that found no cell,
  every row at once.
- No cell free: the name shows the blank cell **and is asked again with the next picture** (its row's signature is
  cleared). Cells let go are free two pictures later, so at worst a tile is blank for two pictures.
- One search a picture: a picture that has found no cell once finds none later.
- The same for the sprite cells' search.
- `SC_TCELLS` can be set small for a test (`-DSC_TCELLS=1024`); `SC_NO_PURGE` builds the old way.

A screen holds 500-1,715 different tile cells (the twelve windows of docs/14), so a change of screen needs at most
~3,400 with the old screen's cells still waiting their two pictures: inside the 4,095.

The CREDITS page's `M` line now ends `T nnnn S nn`: the pictures that found no cell for a tile, for a sprite.
`tools/ymir/pgrun.py` prints them too.

## 3. The ending ran on the fallback

**The cause.** The translation is made from MAME's traces of recorded plays (docs/05, 29). Step 1's play ends 58
frames into the ending. So the ending's code was not in the translation, and the rule of docs/29 did the rest: a call
from untranslated code into a translated subroutine runs it whole on MAME's core. The ending lasts 5,490 frames in
MAME (91.5 s); on the console it ran at a quarter of that speed.

**Four more plays recorded in MAME** (`tools/game/plays/`, logs `rtwork/glog8`-`glog11`):

| play | what it adds |
|---|---|
| `play_end.lua` (82,000 frames) | step 1's play, then no coin, no start and no pokes: the whole ending, the staff roll, back to the title |
| `play_die.lua` (32,000) | the cheats off from frame 7,000: lives lost, the CONTINUE count run out, GAME OVER, new games |
| `play_cont.lua` (32,000) | CONTINUE taken five times - with a credit, and with a coin put in during the count (the game's state 4, the byte at E229D) |
| `play_over.lua` (21,000) | a game lost with area 1's score |

With `play_over.lua`'s score GAME OVER (state 5, 270 frames) goes to the title; the name entry is in `play_end.lua`'s
play, after the ending (section 7).

**Why adding the fallback's instructions was not enough.** `covadd.py` (docs/29) adds what the PC host's fallback
ran. That brought the ending from 52,290,146 fallback instructions to 173,239, and no further: the game's objects
keep the address of their next piece of code in `[bp+0]` and are entered by a jump through it (`0000:4796`, 778
places). The jump is translated code, so the host never sees where it went; the place has no entry, and the fallback
runs from there to the next entry - 17,640 times at `0000:F9FC` alone.

**So the new plays were traced in MAME itself** (`tools/m1/coverage.lua`, now with `COV_WIN="a-b,..."`: those frames
traced whole - the ending 66,550-72,400, the CONTINUE counts, the GAME OVERs), and the coverages put together
(`tools/game/covmerge.py`): `rtwork/sat/game2i`, **35,554 instructions (29,926 before), 43,842 ways**. 309 open
subroutines (297). All ten logs equal MAME on the PC host, interrupt for interrupt but for the known raster
transients (docs/23). The fallback's instructions over each log:

| log | V17's translation | V18's |
|---|---|---|
| `glog8`, the play through the ending, 81,743 frames | 52,290,146 | 14,781 |
| `glog7`, the attract mode | 45,852 | 5,016 |
| `glog2`, step 1's game | 51,142 | 14,785 |
| `glog5` / `glog6` | 71,915 / 86,628 | 20,455 / 21,970 |
| `glog4` / `glog9` / `glog10` / `glog11` | 17,764 / - / - / - | 1,344 / 1,554 / 2,641 / 3,331 |

`ghost` has `NOPOKE_FROM=<frame>` (a play whose pokes end) and `FBFROM=<file>` (where each run on the core began:
how the jumps through `[bp+0]` were found).

**The graphics.** `gfxuse.lua` over the four plays: no new tile, **196 sprite codes not in the pack - 138 of them the
ending's**. The pack (`rtwork/gfx_all4.txt`, `rtwork/gamecd9`): G.BIN 2,410,120 bytes, G2.BIN 106,112, no G3.BIN
any more. G.BIN starts 120 KB lower in the cart (`GM_G_AT` 0x025A8000), which the smaller code (section 6) made room
for; `pack_game.py` and `fsum.py` read the address from `game.h`. VDP2 VRAM 0x30000-0x3FFFF (G3.BIN's) is free.

## 4. The menu

- **The cheats did nothing when switched on in the middle of a game.** They are poked only in a game a player
  started, which the menu knows by the ship's launch (state 9) - and it looked at the state only while a cheat was
  on. Now it follows the state always. In Ymir: INVULNERABLE, INFINITE LIVES and MAXIMUM POWER switched on 12 s into a
  game, poked in 10,616 of the frames after; the ship went through area 1 and its boss without moving.
- **SHIP FLASH < ON / OFF >** (the owner: "can this be turned off?"). While the ship cannot be hit the game shows it
  white every other frame; with INVULNERABLE, for the whole game. The routine (1393h, R-Type Leo MD+FX docs/46) flips
  bit 2 of the player's `[bp+77h]` and takes the ship's own palette (13AAh) or the white one (13BBh). With OFF the
  menu sets that bit before each frame of a player's game (0xE2867, player 2 0xE28E7), so it is always the ship's
  own. No change to the ROM or the translation. MAME (`plays/nowhite_check.lua`): 13BBh called 649 times in 1,298
  frames with INVULNERABLE, 0 with the poke; without the cheat 2 calls, the invulnerable time and the lives as before.
- **AUTOFIRE came on by itself.** The save record was 72 bytes with six options at 65-70 and its sum at 70-71: the
  sixth option was the sum's high byte when read back - ON after any save, and not to be switched off (the menu
  flipped bit 0 of it). The record is 76 bytes now, eight options at 65-72; a 72-byte record is still read (its table,
  its first five options).

## 5. The cart's reads

`CELL BAD` on the console says a read of the cart is now and then not right. A new cell's graphics were read twice
(docs/31) - but not the pack's index before them (the tile codes' bitmap and ranks): a wrong rank is another tile's
graphics, read right twice. Now the rank is read twice too, and the index (12 KB) is copied out of the cart at the
start, each long read until two reads agree, to VDP1 VRAM 0x60000 (free: the sprite cells end there).

Not done: the cart's graphics are not checked against the disc while the game runs (the code is, piece by piece). A
changed bit there is one wrong dot of a tile or, in a packed sprite's mask, a broken quarter of a sprite cell, for as
long as the cell lives.

## 6. The code smaller and faster

The new coverage made the store 1,878,400 bytes - 19 KB past its room. And the owner's bar is 60 frames a second.
`shgen.py`, each step checked on all twelve windows (`rtwork/sat/chk.sh`: every interrupt's state and the memory
equal to the PC's):

| step | what | the store's pieces | instructions run |
|---|---|---|---|
| (V17's shgen, the new coverage) | | 1,728 KB | |
| a call's cold ways through one routine | unwinding, or back at another place: each of the 6,900 call sites had 40 bytes of it; now a jump to `gen_bad` in RAM and the place as two words after it | | none of it is on the fast way |
| a literal once a pool | the uses of an equal value share its long (`_gen_ns` alone was there 6,899 times) | | |
| a near `bra` takes the instruction before it into its delay slot | where that is a plain one (no branch, no delay slot, not PC-relative, no label between) | 1,521 KB | **-4.2 to -4.7 %** in the busy windows |
| a jump on one flag | T straight from the flag's word, not a 0 / 1 made of it and tested again | | -0.2 % |
| `--no-iret-entries` | where MAME's interrupts had returned to started a block (1,285 places, the more the hotter the code): a compare cut off from its jump, a label, an entry of the resume table. The Saturn takes an interrupt only at an interrupt point or in the wait loop; the PC host keeps them | 13,576 blocks -> 12,826 | |
| `shopt.py` | after a function is written, with the liveness of r0-r4 and T over its whole flow: a value nobody reads is not made; a value made in a scratch register and moved to a V33 register is made there ("mov r8,r2; shlr r2; mov r2,r8" is "shlr r8"); a copy only read is not made | 1,479 KB | -2.3 % |

The store: **1,621,028 bytes** (1,859,584 the room before; 1,736,704 now, G.BIN having the rest). The cache in RAM-H
is 315 KB (300).

`SHGEN_PLAIN=1`: none of the layout's two and of `shopt.py`; `SHGEN_NOOPT=1`: no `shopt.py`; `SHGEN_NODEDUP`,
`SHGEN_NOFILL`. The functions' table for calls through a register has 4,096 places (the coverage has 2,239
subroutines; 2,048 before).

**The check's base.** `--no-iret-entries` changes where a counted run takes its interrupts, so the SH-2 build is
held against a PC build with the same rule: `rtwork/sat/h_b3` (`xlat.py ... --exit-dead --no-iret-entries`), itself
equal to MAME's memory at each window's end as `h_base2` was. `chk.sh` uses it (`REF=`), `pg_build.sh` and the game's
`build.sh` pass the option (`NOIRET=` without).

**The speed, in the console model** (Ymir, docs/10; the attract mode, 14,000 frames, the boot in the count):

| | game frames a second | spans of 64 blanks under 50 |
|---|---|---|
| V17 | 54.9 | 16 of 171 |
| V18 | 56.9 | 0 of 169, the least 51 |

Without the boot's 880 blanks V18 is 59.6 a second; MAME's own attract mode is 59.7 (docs/35). What is left is at
the changes of scene: 65 of the 73 frames lost are in 11 spans, each with 8-59 KB of pieces brought in (MAME itself
loses 4-5 frames at some of them). The master's time in
the busy demo (frames 11,900-12,700): 260,000 instructions a frame, 39 % of them the wait loop.

**One thing slower:** the boot (RAM TEST / ROM TEST) takes about 3 s longer in the model with the new coverage.
During it an interrupt waits with the V33's interrupts off, and every interrupt point then goes the long way
(`gen_iq`, 9 % of the boot's instructions). Not looked into further.

## 7. V18 in Ymir (the console model)

- **The attract mode, then a game** (the coin at frame 11,700; the cheats, AUTOFIRE and SHIP FLASH set from the
  menu 12 s into the game; fire held; 24,000 frames): area 1, its boss, into area 2. No picture without a cell for a
  tile or a sprite, 26,158 rows of unseen names let go, 1,400 new tile cells in the busiest picture, the pictures
  whole (nine looked at). 57.2 game frames a second with the boot; 9 of 318 spans under 58, the least 47.
- **The pictures against MAME** (`shots.sh`, `shotcmp.py`, 30 frames of the first 6,200): the title, the demo's end
  and BEST PILOTS equal; **the 13 of demo 1 are 700-4,800 pixels off - the front layer a frame's scroll away from the
  sprites.** This is docs/33 section 4's fault (the slave pairs a frame's layers and sprites not as the board does);
  with V17's slowdowns half the pictures happened to pair right. It is the next thing for the picture.
- **The whole game without a person** (`tools/ymir/fullpad.py`: START, the three cheats and AUTOFIRE from the menu,
  then step 1's play - fire held, the stick swept; 82,000 frames): all six areas and their bosses, the ending, the
  name entry on BEST PILOTS, the attract mode again. The ending ran at the game's own pace (frames 68,500-74,000;
  MAME's is 5,490 frames).

  | | |
  |---|---|
  | game frames | 78,786 in 79,888 blanks: **59.2 a second**, the boot in the count |
  | by 64 blanks (the first 1,024 spans) | the least 51; 11 under 55; none under 50 |
  | pictures | 75,364 of the 79,045 frames given (95 %) |
  | the fallback | 21,730 instructions in all, the longest run 411 (the console's V17: 4.3 million, 1.7 million) |
  | pictures with no cell for a tile / a sprite | 0 / 0; 1,383 new tile cells in the busiest picture |
  | pieces brought in | 4,999 (4.0 MB); the cache gone through 25 times |
  | frames with the cheats poked | 60,574 |

  (The game does have a name entry: after the ending, with the play's score first on the table. `play_over.lua`'s
  score was not on it.)
- The save: the options set in one run are there in the next (the menu's picture), SHIP FLASH among them.
- `tools/ymir/late.sh`: the attract-mode-then-game run above, for any build.

## 8. Not done, not known

- The console: whether the holes and the red screens are gone (the CREDITS page's `T` and `S` should be 0000 / 00);
  the ending's speed; the speed in play.
- The layers a frame from the sprites (section 7).
- The boot's 3 s (section 6).
- The cart's graphics are not checked while the game runs (section 5).
- `gm_speed_hist` holds 1,024 spans: 18 minutes.

## 9. After V18 (in the repository, `GM_VER` 19; no kit yet)

- **The slave's time.** A picture's conversion is 186-226 thousand cycles on average in the console model (a frame is
  447 thousand), its upload 21-25. `main.c gm_conv_hist` (printed by `pgrun.py`): the pictures by their conversion's
  time, the frames the slave took no picture of, the longest. The attract mode, 8,000 frames: 4,446 of 5,259 pictures
  between 98 and 197 thousand cycles; 239 over 295 thousand; **54 longer than a frame, the longest 6.1 million - a
  new screen's 1,400 cells, 4,400 cycles a cell**; 155 frames of 5,416 with no picture (2.9 %). So the pictures lost
  are at the changes of screen, not in the steady play.
- **Letting the unseen names go cost a tenth of the conversion** (18,000 cycles a picture: each row gone through is
  256 bytes of the low work RAM). A row is now gone through only when it is not as it was at its last turn
  (`satconv.c pclean`): 8,000 cycles. The PC's long captures give the same figures to the cell (0 pixels off; 1,926
  and 1,941 cells held).
- `-DGM_PORT_LAG`, `-DGM_SPR_LAG` (`main.c`): the two simple cures for section 7's layers and sprites a frame apart
  (the ports, or the sprites, of the frame before). Both make demo 1 worse (3,000-15,000 pixels off). Tests only.
