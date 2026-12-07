# 40 - The stall: sprite pictures while the layers are made. START a coin, A B C the start. The launch scene's other form; V21

6 Dec 2026. The owner, after docs/39:

- ">stall you keep pointing at is not fixed yet<<< fix this stall please."
- ">Start should add coins and A B or C start. But it looks like Start for Coin and Start for game are the same thing.<"

Nothing here has been on the console. The figures are Ymir's console model and the PC's.

## 1. What the stall is

Area 3's demo, 423 frames in (MAME's frame 8556; a tap on MAME's video ports, `rtwork/frz/ptap2.lua`): **the game
gives PF1 and PF2 each other's map** - PF1's control (port 98h) 0 -> 1 with its X 1C0h -> 26Eh, PF2's (9Ah) 1 -> 0 with
270h -> 1C2h. Every name of NBG0, NBG2 (PF1) and NBG1 (PF2) has to be made again: 3,567 of 3,731 entries, and 415 new
tile cells (PF1's tiles are cut by their priority group, PF2's are not: other cells). The slave takes 2.3-2.5 M cycles
for that picture in the model - five frames - and 8-12 frames on the console (docs/39).

docs/39 said the background stands still there. It does not: MAME's picture changes by 20,000-30,000 pixels in two
frames of every four around it (the eruption shakes the screen).

**What a name costs** (the model; test builds `-DSC_DBGT`, `-DSC_DBGN`: the slave's timer around each step): a
changed name ~360 cycles (letting the old cell go 123, finding the new one 93, the name's word 72, putting it 73); a
new tile ~1,750 on top (a free cell and its old key out 520, the source read and its sum 846 - eight long reads of
the cart past the cache - converting and writing 260, the key in 128); 88 an entry gone through unchanged.

**Tried, and the picture no shorter** (all still in `satconv.c`; the PC check passes with them):
- a small table of the last tiles' cells (`tm_key`, V20);
- the maps keep the base they hold (`bound[]`: a base no longer moves to the other map when a raster part comes or
  goes);
- unseen names let go only when over half the cells are held (`tused`);
- a hash table of cells alone, 16,384 places, the keys read from the cells' own (`ht_cell`); the tiles' index in
  RAM-H (it was in VDP1 VRAM).

The names are needed, and no step of one is the long one. So the picture is not made shorter; what the screen shows
meanwhile is changed.

## 2. Sprite pictures while the layers are made (`gm_yield`)

`satconv.c`: `sc_frame` is two parts now, `sc_layers` and `sc_sprites`, and the layers' part calls the caller
(`SC_YIELD(nbg)`) before each row, before each name it makes again and in the purge. `main.c gm_yield`, at a blank's
start (the master's count of blanks moved):

- the sprite list made in the blank before goes to VDP1 (`vdp1_flip`, one word);
- the kept VDP2 part of the picture before is written (it waited for the pass's end until now), the colours, the
  sound board's commands (they waited too: 130-200 ms on the console);
- when the pass is a frame and a half old - or most of a frame and still at NBG0 / NBG1 - the newest frame's
  sprites are converted (the master's copy of the sprite RAM, read past the cache) and listed for the next blank.
  The game's frame number comes some time into the blank: asked for at each call until it is there.

At the pass's end the sprites are the newest frame's, not the pass's own (a step back otherwise). A pass with one
blank in it - a late picture, 30 a second - is as it was: sprites a frame ahead of their layers at every second
picture would shake against the ground.

The sprite cells count pictures by their own counter (`sfr`); a list that was made and never shown does not advance
it (`sc_sprites`' `adv`), so the shown list's cells stay safe.

**The end of the long picture.** Its 3,567 names went over the list's 3,072: the last 500 were written as they were
made, under the old registers, and the rest in the blank before the registers. In the model that frame was torn - 40,352
pixels off MAME. Now:
- the lists are 4,096 names each (VDP1 VRAM 0x60000, where the tiles' index was);
- a list over 512 names: the registers first, then the names (`pv_write`);
- satconv makes a layer's rows from the top of the screen down, and a long list is written 48 names of each layer in
  turn (`nl_flush`, `nl_seg`): the writes go down the screen on all layers together, ahead of the raster.

**In the model** (`shots.sh` at Ymir's frames 10,962-10,995, `shotcmp.py`):

| | the first build (sprite pictures only) | V21 |
|---|---|---|
| the whole picture stands | (V20: 6-7 frames) | 1 frame (10,969) |
| sprites then | 3 new in 5 frames | new every frame, 10,970-10,974 |
| the layers stand | 7 frames | 7 frames (10,968-10,974) |
| the frame the new layers come | torn, 40,352 pixels off MAME | whole: 6,325 off MAME's 8557, the sprites' (they are newer than the layers) |

**Still there:** the layers stand 7 frames in the model, and by docs/39's ratio 10-14 on the console - the shake
pauses, the ships and shots go on. To take that away the names would have to be made before the game asks for them
(a third map a layer, kept ready with the other playfield's base): VDP2 VRAM and RAM have no room for it as they are
laid out. Not done.

Over runs (the model):

| | V20 | V21 |
|---|---|---|
| attract mode, 14,000 frames: pictures | 11,307 | 11,284 |
| game frames with no picture of their own | 66 | 87 |
| sprite pictures made in a pass / shown | - | 77 / 60, in 11 passes |
| blanks a pass found too late to show one | - | 6 |
| the longest picture | 4.4 M cycles | 6.0 M (the sprite pictures are inside it) |
| game frames a second | 56.8 | 56.8 |
| `late.sh`, 24,000 frames: game frames a second | 57.2 | 57.2 |
| pictures / sprite pictures shown | 20,930 / - | 20,896 / 68 |

Pictures against MAME's (300 of demos 1 and 2): 132 equal (V20: 131), 93 over 3,000 pixels off (86), 1 over 10,000 (1).
PC (`m92ref M92_SAT=1 M92_SRC=1 M92_NOPIC=1`, the game's pack, satconv built with `-DSC_NAME_PUT`): 0 pixels off in
23,700 + 13,200 frames - also with `-DSC_YIELD_TEST` (a sprite picture made inside the layers' part at every 37th call).

**The CREDITS page**: `Y nnnn` (first line) the sprite pictures shown while a long picture's layers were made; `Z nn`
(the SPEED line) the blanks such a pass found too late. On the console Z may be far higher than the model's: the
blank is known by the master's count, and the pass looks at it between names.

## 3. START a coin; A, B or C the start

`menu.c gm_pad_frame`. Up to V20 a tap of START put a coin in when there was none and sent the start half a second
later. Now:
- **START tapped: a coin, every tap** (X, Y, Z too). START held half a second: the menu, as before.
- **A, B or C pressed: player 1's start**, as well as what the button does in play. The board takes a start only with
  a credit and no game of that player's running.
- Pad 2: START, X, Y, Z coin 2; A, B, C the 2 players' start.

In Ymir: two taps of START - CREDIT 1, CREDIT 2, the title stands 600 frames, no game; START then A - the game
starts (`late.sh`, `fullpad.py` have the new keys).

## 4. Found on the way: the launch scene at a quarter of its speed

The first `late.sh` run of the new keys: **the launch scene after the start ran at 13-16 game frames in 64 blanks
for 450 blanks**. Not the keys, and not V21's: it is in V18-V20.

- **The launch scene has two forms.** MAME, a tap on the fetches at 3000:451B (`rtwork/intro/tapplay.lua`, over twenty
  start times): with no button and no direction held through the scene, a start on every second frame runs code at
  3000:423B-4282 and 451B-456E that the other frame's does not. Every play recorded so far started on the other
  frame, or held buttons through the scene: 83 instructions were in no coverage.
- **What code the translation lacks costs.** It runs on the core an instruction at a time, and the dispatcher asks
  the resume table after each (`pg_find_res`). An answer was kept only when it was a place; "none" walked the hash
  and read a 256-byte block of the table from the cart, with its sums, each time: 30,232 blocks in that scene
  (673 in the same run without it), ~7,500 cycles each in the model.
- So any start on that frame, on V18-V20, with the buttons let go: seven seconds at a quarter speed in the model.
  **Whether the owner's console showed it is not known** (a 50 % chance a start). **And the same cost falls on any
  code the plays missed** - it may be part of why area 5's demo ran at 88 % on the console (docs/39): a guess, not shown.

Done:
- `pg.c`: "none" is kept too (as 1 - no address is odd). 12 windows of the paged check: `irq-states same memory-off 0`.
  With that alone the scene's blocks fell from 30,232 to 5,904 and it still lost 175 frames in 600 - the core itself.
- `tools/game/plays/play_odd.lua` (`ODD_START`, `ODD_QUIET=1`, `ODD_2P=1`) traced in MAME (`coverage.lua`, the scene
  whole): coverage `rtwork/sat/game2j` = `game2i` + ten traces, **35,637 instructions (35,554), 43,987 ways**.
  Under MAME's debugger the frame the start falls on is the other one: both were traced, quiet and not, one and two
  players.
- In Ymir, the start 46 and 47 frames after the coin: 56.3 game frames a second both, 604 instructions on the core,
  506 blocks, no span of 64 blanks under 49.
- `-DGM_FBLOG` + `pgrun.py`: the places the fallback is entered, how often - **the way to see this class: the PC's
  `ghost` cannot** (its translation has an entry at every block; the Saturn's only at a function's start and the
  resume places - `ghost` counted 57 fallback instructions over the very play that lost seven seconds).

**Open:** other scenes with a form no play took. What tells: a slow stretch with `FB` (the CREDITS page) climbing by
thousands; in Ymir `EXTRA=-DGM_FBLOG` names the places.

## 5. V21

Kit `work_claude\game_v21` (`GM_VER` 21; build `rtwork/kit21`, coverage `game2j`, pack `gamecd10`):
sections 2-4. `bp.sh` with `COVER=/home/claude/rtwork/sat/game2j GAMECD=/home/claude/rtwork/gamecd10`.

Waiting for the console:
- the volcano demo 423 frames in: the ships and shots should go on; the background still for a fifth of a second;
- START = coin, A / B / C = start; several starts - the launch scene at its speed each time;
- the CREDITS page: `Y`, `Z`, `FB`;
- area 5's demo (the room): its speed, with `FB` before and after.

## 6. Tools

- `tools/pic/satconv.c`: `-DSC_YIELD=<function>`, `-DSC_YIELD_TEST` (PC), `-DSC_DBGT` / `-DSC_DBGN` (the steps' times
  into `dbgt[]`, with `-DSLOWLOG`).
- `tools/ymir/pgrun.py`: the sprite pictures' counts; with `-DGM_FBLOG` the fallback's places.
- `tools/game/plays/play_odd.lua`.
- **A new way to start, or a pad script changed: run the start on two frames next to each other (`YMIR_PAD` ...`:A`
  a frame apart) and read the spans and the fallback's count** - a scene's form can hang on the frame.
