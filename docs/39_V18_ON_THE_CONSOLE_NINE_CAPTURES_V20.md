# 39 - V18 on the console: nine captures, read. The slave's time; V20

6 Dec 2026. The owner, V18 on the console (the sound right after the restart, docs/38):

- "There are slow downs and glitches 2026-12-06 12-13-55 always the same spot. I think the invincibility switch is
  corrupting graphic. Remove the toggle and make the arcade setting the default. continue your fps work"
- "13-09-14 shows the glitch that always there again. The glitching in room 13-10-22 is new and just started
  happening in v18"
- "13-25-56 is the glitch that happens all the time. one of the options is causing the glitching in 13-32-22"

Nine captures: four of the attract mode, four of play (areas 2 to the ending, the menu's CREDITS page 13 times),
one of both.

## 1. The glitch that is always there: the volcano demo, 423 frames in

`tools/vid/odd.py` (new: the frames unlike both neighbours, the stretches the picture stands still) on the four
attract captures: **the picture stands still 8 to 12 frames, 423-441 frames after the demo of area 3 begins, every
time** (12-13-55: 12 frames; 13-09-14: 10; 13-25-56: 12; 13-32-22: 8). The game goes on meanwhile: the first new
picture differs from the last as 13 frames apart do. MAME has no stall there (`tools/game/frz.lua`: the sprite RAM
stands still only at each demo's end and in the title).

It is the slave: one picture takes that long to convert. The console model has it at the same place (a test build,
`-DSLOWLOG -DSC_DBGCNT`: the pictures over 400,000 cycles, with what was in them): **2.3 M cycles - 91 rows gone
through whole, 3,567 of their 3,731 entries changed, 417 new tile cells**. The game writes three layers' names again
there; the picture looks the same before and after. No option has a part in it: the cheats are poked only in a game
a player started, and the stall is in all four captures.

**Not shortened in V20** (section 5): what a changed entry costs is the same.

Two more, a frame each:
- each demo's first picture is whole and bright for one frame; MAME fades the demo in from black. Ours, not found.
- BEST PILOTS to the title: one grey frame is the board's own (MAME frame 3836); the console shows a second, part of
  the logo on grey, four frames later. Ours, not found.

## 2. The room (area 5's demo, 13-10-22)

MAME's pictures of that demo taken (frames 14,900-17,519, `tools/vid/shots.lua`) and the capture matched to them
frame by frame (`tools/vid/scan.py`, `offmame.py`, `sheet.py`):

- **The pictures are MAME's.** 221 of 2,218 frames have blocks off MAME's, all of them a sprite or a gate a frame
  early or late.
- **The gates changing between cyan and yellow every two frames are the board's own**: MAME shows the same.
- **The game runs at 88 % of its speed there**: 1,838 MAME frames in 2,100 capture frames. With the gates' two-frame
  change that reads as a stutter. The console model says full speed for V18 in that demo (and 43-58 of 60 for V17,
  the same run of 20,500 frames): **the console is slower than the model there, by more than its usual 5-14 %** -
  not explained. Whether V17 was better on the console in this demo is not known; nothing in the model says so.

If the fault the owner sees there is something else, it needs pointing at (a time in the capture).

## 3. Play (12-24-15, 12-27-48, 12-31-22, 12-35-56)

`tools/vid/fps.py`: 55-60 new pictures a second through areas 2 to 6 and the ending (49-58). One slow part: **area 2,
14 s at 33 pictures a second** while the program's frames went on at 58 (the CREDITS page before and after: 843
frames, 421 pictures) - the slave again, a picture every second frame.

The CREDITS page, 13 readings over 35 minutes:
- `PG ... R 00 CD 00/0`: no read of the code store made again, none repaired. `T 0000 S 00`: no picture short of a
  cell (docs/37's fault is gone). `G` 54 to 66: the cache gone through once in ~30 s.
- **`CART 000E 0268C000`, later `0015 02684000`: 14, then 21 of the cart's 4 KB blocks not as loaded**, all in the
  graphics; `M`'s second word `0003 0000`, later `0004 0000`: four reads of a cell's source made again. The same
  figures on every reading until the next step: contents, not a read. A bit of a tile or a sprite wrong until the
  next load. V20 counts the cells made from such a source (section 4); it does not put them right.
- `SPEED` read 18 and 50 once each with the picture at 60 before the menu opened: not to be trusted from inside the
  menu.

Leaving the menu: one picture with the box white (its colours given back while VDP1 still showed it), then about
11 frames still - the menu waited for the button to be let go.

The white and red discs, the white ship, the bosses white every other frame under fire: the board's own (the demo's
are MAME's pixel for pixel, docs/37).

## 4. V20

**The menu** (the owner): SHIP FLASH is gone - the ship flashes white while it cannot be hit, as the board shows
it. The box's colours are given back two blanks after its last picture; the game goes on at once when the menu
closes, the button held then left out until it is let go.

**The slave** (`tools/pic/satconv.c`):
- **A layer's rows when its scroll passes 8 pixels.** Every row was gone through whole (its 41 entries) each time
  the lines' left edge moved a column: 250,000 cycles, and with it a picture over a frame every 32 frames of a slow
  scroll. Now only the columns that came in, if the master counted no write to the row; and a shown row keeps its
  mark when the entries outside its columns are let go. Test build `-DSC_PART_CHECK`: the columns left out read
  anyway, 0 not as they were in 11,847 pictures.
- **A new cell's source read once.** `pack_game.py` writes G4.BIN: a byte a tile and a byte a packed sprite, the sum
  of its bytes (52,332 bytes, VDP2 VRAM 0x30000). The source is read through the cache and held against its sum; a
  read that does not agree is made again past the cache (`rderr`), eight none right: the cell is made and counted
  (`rdbad`). Up to V19 every new cell was read twice - a sprite's second time a byte at a time past the cache - and
  read back from VRAM. The read back is gone (`wrerr` was 0 in every report since V15; `-DSC_WRCHECK` has it). The
  index is read once (it is in VRAM since docs/37). `m92ref M92_GPACK=` reads G4.BIN; `M92_GFLIP=<n>` changes n bits
  of the pack first: 20,000 bits, 478 cells found.
- The tile variants by longs, the sprite unpack by nibbles of the mask.
- The tile keys looked up last in a direct table (`tm_key`, 6 KB with the program). **No gain in the model**; left
  in for the console's sake (the hash keys are in the low work RAM), to come out if it shows none there.
- PC: 0 pixels off in the 12 windows (plain, and the pack with its sums), 0 in docs/37's 23,700 frames.

**The CREDITS page**: `M <memory> <rderr><rdbad>` (the second word's low half was `wrerr`); `FB ... L ... S <the
pictures the slave took over 491,000 cycles for> <its longest, ms>`.

**In the console model**, 14,000 frames of the attract mode:

| | V19 | V20 |
|---|---|---|
| pictures | 11,097 | 11,307 |
| game frames with no picture | 294 | 66 |
| pictures over 400,000 cycles | 152 (with the sums only) | 17 |
| a picture's conversion, mean | 188 k cycles | 172 k |
| the longest picture | 6.7 M cycles | 4.4 M |
| game frames a second | 56.8 | 56.8 |

Pictures against MAME's (300 of demos 1 and 2, `shots.sh` + `shotcmp.py`): 131 equal (V19: 127), 21 far off (22).
`late.sh` (the attract mode, then a game with the cheats on, 24,000 frames): 21,851 blanks, 20,930 pictures, 76 game frames with no picture, no picture short of a cell, 0 rows changed with no
write counted, 0 reads made again.

Kit `work_claude\game_v20` (`build\game.iso` md5 `5fca05f0...`).

## 5. Not done

- **The pictures that change everything** (the volcano demo's, each demo's first, a new area's): 2.3-4.4 M cycles in
  the model, as before - 88 cycles an entry gone through, 330 an entry changed, ~1,200 a new tile on top; the console
  takes about twice the model's time for them. The tile key table (above) did not move it. Next: the entry loop
  itself (two layers read PF1's rows, each name a call out), or the sprites and the layers apart - the sprites every
  picture, a layer's names and scroll together when all its rows are done - which would hide the stall where the
  background stands still, as it does at the volcano.
- The master in the room on the console (section 2).
- The two single frames (section 1).
- The cart's blocks changing: counted, not put right.

## 6. Tools

- `tools/vid/odd.py <capture>`: odd frames and still stretches.
- `tools/game/frz.lua` (`FRZ_OUT`, `FRZ_END`): MAME's game state, area and a sum of the sprite RAM a frame.
- `-DSLOWLOG` (+ `-DSC_DBGCNT`): `pgrun.py` lists the pictures over 400,000 cycles - the blank, the cycles, new
  cells, rows whole + in part, entries gone through and changed, each layer's time.
- `tools/ymir/mapnm.py`: `NM=` for `pgrun.py` on a kit kept with its map only.
- **A capture is read with `odd.py` and `fps.py` first, and a scene held against MAME's with `scan.py` /
  `offmame.py` before it is called a fault**: the room's flicker and the grey frame are the board's.
