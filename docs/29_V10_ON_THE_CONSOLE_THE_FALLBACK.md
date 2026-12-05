# 29 - V10 on the console: the fallback ran whole subroutines (5 Dec 2026)

## 1. The console (the owner's two videos and the stop report's photograph)

| what the owner saw | what it was |
|---|---|
| 1. cannot start a game (CREDIT stays 0) | a coin tap lasted one of the program's frames, because the title ran at ~2 frames a second (below), and the game does not count that |
| 2. the title at ~2 frames a second | the title's code runs on the fallback |
| 3. after a minute or two the demo at ~1 frame a second | the same: the demo's code on the fallback |
| 4. the stop report, STOPPED - THE MASTER CPU | no frame of the program in 3 s: slowness, not a hang |

The report's figures: 17,639 frames of the program in 19,066 blanks, FALLBACK 4,264,116, FALLBACK LONG 2,000,000 (its
cap), VRAM MISSED 0.

## 2. The cause, found on the PC

**None of this is the console's alone.** The Ymir tests of docs/22-28 always put a coin in at frame 2,700, so they
never ran the attract mode for minutes. With no input, V10 in Ymir runs 2,263,828 fallback instructions by blank
10,151.

- Step 1's run puts its coin in at frame 600, so the coverage holds none of the attract mode after its first 9
  seconds: 1,510 instructions (a 22,000-frame MAME log with no input, `glog7`).
- The fallback's rule made that fatal: **a call met on the fallback ran its whole subroutine on MAME's core until it
  returned**, even when the subroutine was translated. The reason for the rule: a translated subroutine stores at its
  returns only the flags its known callers read.
- So one untranslated `call` at 3000:1824 put the whole title sequence (480 frames) on the core. 3000:1830, 3000:0095
  and 3000:1cd5 did the same for the demo and the rest of the cycle.
- On the PC that is only a count: `ghost` on `glog7` ran 52,409,624 fallback instructions in 21,740 frames. On the
  console the core is far slower than Ymir's model has it: the title ran at ~2 frames a second.

## 3. The cure: open subroutines

- `ghost CALLEES=<file>` lists every subroutine called from the fallback, over all six MAME logs (`glog2`-`glog7`):
  297 (`rtwork/sat/open.txt`, made by `tools/game/open_iter.sh` until the list stands - two rounds).
- **`xlat.py --open <list>`** (shgen passes it on): such a subroutine has an unknown caller, so every flag is live at
  its returns - the rule interrupt handlers already had. The list goes into `v33_open[]`; `v33_is_open()` and
  `v33_has_fn()` are in `rt_run.c`.
- **The fallback** (`glue.c`, `ghost.cpp`) now steps one instruction. After a call it goes back to the dispatcher
  when the subroutine is open (the translation runs it) or untranslated (stepped an instruction at a time). Only a
  translated subroutine that is not open still runs whole on the core.
- **301 more instructions** in the translation: those the fallback ran 250 times or more in any log
  (`tools/game/covadd.py`; coverage `game2f`, 29,926 instructions).

All six logs still equal MAME, interrupt for interrupt. The fallback's instructions over each log:

| log | before | after |
|---|---|---|
| `glog7`, the attract mode, 21,740 frames | 52,409,624 | 45,852 |
| `glog4`, a lost game, 13,743 | 6,022,272 | 17,764 |
| `glog2`, step 1's game, 66,444 | 2,109,698 | 51,142 |
| `glog5`, without MAXIMUM POWER | 1,549,471 | 71,915 |
| `glog6`, two players | 3,624,187 | 86,628 |

In Ymir (console model):

| run | before | after |
|---|---|---|
| the attract mode, 22,147 blanks: fallback | 4,407,649 | 49,275 |
| docs/24's scripted game: fallback | ~25,000-31,000 | 4,881 |
| docs/24's scripted game: the master's spare time | 62.5 % | 68.7 % |

## 4. The room

The open subroutines' extra flag stores put COLD.BIN 548 bytes past its room, over G.BIN's start. The console build
did say so on its screen, but the build itself did not stop.

- `conv.sh` now fails the build when COLD.BIN is past `GM_G_AT`.
- G.BIN starts at 0x025BE000 (was 0x025B8000): 24 KB more for code.
- COLD.BIN is 1,818,672 of 1,826,816 bytes; G3.BIN (VDP2 VRAM) is 56,236 of 65,536.

## 5. The pads (`menu.c`)

- **A coin** (X, Y or Z) is held six of the program's frames from the press, however short the tap.
- **START with no credit** puts a coin in and sends the start half a second later, so START alone begins a game. The
  credits are the game's byte at 0xE003D (MAME: 0, 1 after a coin, 0 after the start). In Ymir a 5-frame tap of START
  starts the game. Pad 2 does the same with coin 2 and 2 Players Start.
- **The cheats** waited for `gm_save_ready()`, which was only ever set with the backup RAM mounted. It now follows the
  game's RAM test with or without it.

## 6. Checked again after these changes

- `SC_VGEN_CHECKALL` + `UPCHECK` in a two-player game: `vbad` 0, `upcheck` 0.
- `vsites.lua` over the attract mode (22,000 frames, VRAM and palette): no writer the lists lack.
- Pad 2 with every button held from power-on (an empty port read as a pad): pad 1's coin and start work, and the
  fallback stays small. An idea tested and dropped.

## 7. For the next console run

The menu's CREDITS page shows the run's counts: F the program's frames, P pictures, V blanks, FB the fallback's
instructions, L its longest run. A photograph of it at any time says how the console keeps up. Still open: why MAME's
core is so much slower on the console than in the model (the model is right to 5-14 % for the translation). It no
longer runs for more than an instruction or two at a time.

## 8. Kit

V11: `S:\!\Saturn\work_claude\game_v11\` (the loading screen and the report say V11).
