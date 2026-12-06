# 36. V16 on the console: it plays; the menu's report; the dots on the first lines (V17)

5 Dec 2026, 23:18. The owner ran V16 (docs/35) on the Saturn and sent seven captures: **"A lot better. Playable.
Problem when entering options menu. Red Screen but continues but corrupted. Seems to happen when making any change in
the options."** And: **"There is noise at the top of the videos. Thats not from the hardware. It looks like bus noise
from the cartridge and or CD."**

V17 is in `work_claude\game_v17` (`game.cue` + `game.bin`; `build\game.iso` md5 `33a51bf81147d5e1ad47ad972ddbe969`).

## 1. What the captures show

- **No stop.** The attract mode whole - the three demos and BEST PILOTS, twice round (`22-58-01`); a game of area 1
  played from the start to its boss, three minutes (`23-11-54`). The first build since the stops began (V12) that
  ran through on the console. Whether it was the code out of the cart, the A-bus lock or both is not known.
- **The speed** (`tools/vid/fps.py`: the new pictures in each second of the capture): demo 1 55-60 a second, demo 2
  50-59, the game of area 1 48-58, mostly 52-57. V14 was 44-46 in the demos. Better than the model said (docs/35:
  55.2 for V16 against 54.8 for V15): V15's code in the cart cost the console more than the model has.
- **The stop report after the options menu** - section 2.
- **Dots on the picture's first two lines** - section 3.
- After the report the colours were wrong for the rest of the run, and in one run tiles too (section 2).
- The CREDITS page was not in the captures: `PG ... R nn CD nn/n` (reads made again, pieces from the disc) is still
  to be seen.

## 2. The report after the menu

The report in `23-09-37` (`WHY 00040000`, master at 3, slave at 1, no exception): the master's blank found no picture
for 3 s while frames went on. Both CPUs watch the other (docs/32): the watch is off while the menu is open, **but the
clocks were not set again when it closed** - a menu open more than 3 s left "no picture for 3 s" (or, on the slave,
"no frame for 3 s") true at the first blank after. The game was not stopped; the report then kept the colour RAM
(`ps_stop`), so the game went on in the report's colours.

Reproduced in Ymir with V16's disc (`YMIR_PAD="5000-5060:S,5400-5404:A"`: the menu open 5.7 s, RESUME - the report in
the next frame). **I had tested the menu's page, never leaving it after more than 3 s.**

V17:
- while the menu is open (`gm_where_m` 7) or a piece is read from the CD (8, `pgs.c`) both clocks are set each blank;
- a picture uploaded after a report gives the colours back to the game.

In Ymir: the menu open 5.7 s and 11 s (an option changed, saved), then RESUME: no report, the game goes on right.

## 3. The dots: colours written outside the blank

On a black title the first two picture lines show groups of dots for one frame every 32 frames, and in every frame of
a fade. The dots come in pairs, eight to a group, a group every 37 pixels (157 CPU cycles).

A write to the colour RAM while the picture is drawn shows as a dot. `pal_apply` wrote all 1,024 colours whenever the
master gave a palette copy - every 32nd frame even if nothing changed (docs/33), every frame of a fade - as the last
thing in the blank (docs/31's order); a pair is its two writes of a long, a group the eight colours of a cache line,
the gap the line's fetch from WORK RAM-L. The whole write is ~11 lines; the blank of the 240-line picture has 23, and
what goes before (the line tables, the registers) takes ~14 on the console: the last two lines' worth of colours were
written after the blank's end. Not the cart's bus nor the CD's - the slave's own writes, late.

V17: the slave keeps what the colour RAM holds and writes only the colours that changed (none at the 32-frame copy of
an unchanged palette); before each four longs it reads the screen status and the line counter (`VCNT` bits 9-1) and
stops outside the blank or in its last two lines - the rest goes in the next blank.

In Ymir the colours are right (pictures against MAME as before: 21 of 30 equal); **Ymir does not show the dots**, so
only the console can say they are gone.

## 4. Open

- The console: V17 - the menu (open it long, change an option, leave), the first lines, the CREDITS page.
- The speed (docs/35 section 6): 50-57 in play on the console; the list there is not begun.
- After a reset the Saturn asked for its language and clock (`23-04-25`). The program never writes the SMPC's memory;
  not looked into.
