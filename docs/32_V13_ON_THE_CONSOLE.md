# 32. V13 on the console: every frame of the captures, the audit, V14

5 Dec 2026. The owner ran V13 (docs/31) on the Saturn and sent a 60 fps capture (150 s): "Feels slow. What is the
current FPS? The high score screen flickers. Still crashes on second demo screen". Then: the loading screen's first
line "R-Type Leo Loading v.#" in blue; "finish the audit before moving too far forward"; "look at every frame of the
videos I sent you for glitching and any missing tiles".

## 1. Every frame of the two captures

The two direct captures of 5 Dec were read frame by frame by program: V12's (15,518 frames, 258 s) and V13's (9,008
frames, 150 s). `tools/vid/`:

| tool | what it does |
|---|---|
| `scan.py` | each capture frame scaled to the game's 320 x 239: the MAME frame it is nearest to, and the 8 x 8 blocks unlike both the frame before and the frame after while those two agree (a single-frame event) |
| `mself.py` | the same test on MAME's own frames: the game's own single frames (a flash, a blinking logo, an effect drawn every second frame) are not the console's |
| `offmame.py` | each frame against its MAME frame and the three before and after it: blocks off all seven |
| `sheet.py`, `strip.py` | the pictures of chosen frames beside MAME's or their neighbours, for the eye |

MAME's reference is now every frame of the attract mode from 500 to 10,516 (10,017 snapshots; before, eleven windows
of 360). The flagged frames were then looked at - not all of them: the largest of each kind and a sample of the rest.

| | V12 | V13 |
|---|---|---|
| frames | 15,515 | 9,005 |
| single-frame events of 100 blocks or more (the screen has 1,160) | 193 | 5 |
| of 30 or more | 960 | 79 |

**V13, what is on the screen that MAME does not show:**

| what | where (capture frame, time) | cause |
|---|---|---|
| **Sprites gone for one frame.** On BEST PILOTS, letters and digits (several at once: "BEST PI OTS", "12 400", "2 D"); in the demos a laser with gaps, the laser's diagonal beams, a whole tower (frame 5354) | BEST PILOTS: 150 of the 310 frames of 105-110 s. Demo 1: 31 frames flagged in 40 s, demo 2: 10 in 12 s (the two looked at are these) | VDP1's command list was rewritten in place while VDP1 was drawing from it. A sprite whose command had moved in the list was read in neither place. V14: two lists (section 5) |
| **A layer wrong for one frame**: a band of dotted tiles across the top of a black screen (2331, 38.9 s); a whole grey frame between black ones (2935, 48.9 s); LEO as yellow vertical bars (3038, 50.6 s); the R-TYPE logo smeared upward on the left and LEO cut to its L, on the standing title (7234, 120.6 s) | four frames, all in the title sequence | **not found.** Section 4 says what is suspected |
| a white frame with the score table in black (6963) | once | the game's own: MAME frame 3836 is the same |
| LEO white for a frame; a chain of blue rings every second frame | several | the game's own (MAME 1160 / 4291; 2734-2750) |

**No tile was found missing for longer than a frame in V13**, in the parts MAME could be laid over (demo 1, BEST
PILOTS, demo 2). The title's reveal cannot be laid over MAME frame by frame: on the console it runs on the blank count
while the game's frames run slower (section 2).

**V12** had the same sprite drop-outs and many more single frames: the sprites a frame behind the layers (docs/31),
and in its third demo (the rock level, 205-240 s) **a whole layer gone for a frame** - the rock wall, the rock spire
(frames 12711, 12901; 109 single frames of 150 blocks or more in that level, four looked at), and the row of white
dots at the top (14323). V13 changed how a picture's
VDP2 part is given (docs/31), and its demos 1 and 2 show no such frame; **V13 stopped before the third demo, so that
level has not been seen on the console since.**

The capture tools compare what the eye would: the capture is soft (4.1 capture pixels a pixel) and its colours are not
MAME's exactly, so a single wrong pixel is below what they see. A wrong 8 x 8 tile is not.

## 2. The speed

My answer to "what is the current FPS" from the stop report's counters (56) was wrong: `M92 FRAMES` counts the
vblank interrupts the game was given, and the game is given nearly all of them. When its main loop has no new frame
ready, the vblank's handler shows the last one again: the M92's own slowdown. The game then runs slow, not jerky.

Measured from the capture (one frame a second matched to MAME's frame, `tools/vid/vspeed.py`):

| part | game frames a second |
|---|---|
| title, BEST PILOTS | 60 |
| demo 1 (the desert) | 46 (29-58) |
| demo 2 (the forest) | 45 |

**So the demos run at three quarters of their speed on the console.** The console model in Ymir, measured the same way
now (the picture's MAME frame against Ymir's frame), gives 51 in demo 1: the model was 12 % fast, as docs/10 found,
and the game was never within a frame there - docs/13's "10 of 12 windows within a frame" was the windows, not the
demo. The master SH-2 is too slow for the busy scenes; that is the next piece of work after this round, with a number
to work against.

V14 counts it: `gm_logic` (glue.c) is the vblanks given with a frame ready. The menu's CREDITS page shows `SPEED nn
LOW nn` - the last 64 blanks of play and the lowest since the start. In Ymir demo 1 reads 52, low 45.

Two tests are on that page (X steps through 0-3, the low counted again): bit 0, the slave pauses between its looks at
the master's words (each look is a bus access past the cache, and the CPUs share the bus); bit 1, a picture of every
second frame only. If either raises SPEED on the console, it says where the time goes. Neither is measured here: Ymir
does not model the two CPUs waiting for the bus.

## 3. The stop

The report's values again, read with what the program does:

- The slave drew it from its wait for a blank with a picture ready (`AT SLAVE 3`): no blank for 3 s. Its picture was
  of frame 5,705, the last the master gave it. The master had passed its wait loop since its last interrupt
  (`AT MASTER 3`), and at the last blank it was in ordinary game code (`MASTER PC` in the forest's object code).
- So: **after blank 6,089 the blank's interrupt stopped coming, with the game otherwise as on any frame.** The save had
  not run (`SAVE 10`: mounted, no write). Whether the master's CPU stood, or ran on waiting for a blank that never
  came, the report cannot say.
- I read docs/31's report as "the master CPU itself dying". One thing in that report misled: the master's own blank
  handler can draw the report too, and it then summed the memory inside the interrupt - seconds with the blank count
  standing. V14: the sums are the slave's alone.

**The cause is not found.** What V14 does about it:

- The CPU's exceptions are caught on both CPUs (illegal instruction, slot, address errors): vector, PC, SR, PR, SP,
  R0-R14 kept, the CPU stands, the other draws the report.
- With no exception and no blank, the slave asks the SMPC for an NMI of the master (NMIREQ) - the one interrupt no mask
  holds. Its entry keeps the same registers. The report then says where the master is and what its interrupt mask is
  (`EXC SR`). An NMI not asked for (the reset button) goes to the Boot ROM's handler as before.
- The SCU's mask is written back at the end of each handler from the Boot ROM's copy (Jo Engine's way). V14 never
  masks the game's four interrupts whatever the copy says, and after a quarter second without a blank the slave
  writes the mask again; if the blanks come back the game goes on (`R nn` on the CREDITS page counts it). The report
  shows the copy and the SCU's pending interrupts (`IMS`, `IST`).
- The report: who drew it and why (`WHY`), the V33's IF, its interrupt hold and the interrupt asked for (`IF`), the
  main loop's frames ahead, the controller's mask and the board's line (`W32`), both stacks' low marks.

Checked in Ymir: the master in a loop with its interrupts masked is found by the NMI (vector 11, PC in the loop, SR
F0); an illegal instruction is reported with its address and the word there.

## 4. The audit

Read line by line this round: `shgen.py` (the SH-2 generator), `rt_run.c`, `glue.c`, `m92m.c`, `main.c`, `menu.c`,
`save.c`, `snd.c`, `satconv.c`'s sprite part and tables, `pack_game.py`, `conv.sh`, `sums.py`, and Jo Engine's SMPC
and CD parts that the game calls. Found:

1. **An interrupt the board cannot give** (`glue.c`). On the M92 a vblank comes 16.7 ms after the last, never while
   that one's handler runs; the handler opens the interrupts with its first instruction and is not written to be
   entered twice. Here a Saturn blank that came while the handler ran set the flag again, and the handler's next
   interrupt point was given the frame's raster interrupts and a second vblank, inside the first. It happened after
   anything long in the frame hook - the menu closing, a save - and by a race of a few microseconds otherwise. V14: no
   interrupt while a vblank's handler runs, no vblank without a Saturn blank for it (`v33_irq_vector` returns -1,
   `rt_run.c` goes on). Not shown to be the console's stop: no save had run and the menu was not used.
2. **The address rule, checked on the whole game.** `shgen.py` does not clean a register plus a byte's displacement
   to 16 bits; docs/13 measured that on 12 windows. `XLAT_EACHK=1` puts a check at every such sum in the PC build:
   over all six MAME logs (boot, play, two players, the attract mode: 553,000 interrupts) **0 pass 64 KB**. The other
   results of those runs are as before (0 vectors off, the transient raster states).
3. **Two holes in the generator, neither in the game's code**: a byte exchanged between memory and AH / CH / DH / BH
   lost the memory's address (now left to C; the game has none), and SP loaded from memory was left sign-extended
   until the block's end, which a push in the same block would have used (now cleaned at once; the six loads in the
   game were each cleaned by their block's end - the generated code moves one instruction at those six places and is
   otherwise identical).
4. **The stop report** summed the memory inside the master's interrupt (section 3), and made the sums again every 3 s.
5. **SCU timer 0** went on firing at the last split's line on screens with no split, writing NBG2's second part's
   values (zeros) there. Now off when a picture has no split. Not seen to show.
6. `vdp1_list`: more commands than a list holds dropped the front sprites; now the back ones.

Open, said plainly:

- **Flags at an indirect jump or call to code the traces never ran.** A flag is kept there only if a target the traces
  saw reads it. Such code runs on the fallback; the console and Ymir ran the same 7,389 fallback instructions up to
  the stop, so this was not in play. Making every flag live there changes the generated code and needs the whole
  check again: not done this round.
- **The slave reads the V33's memory while the master runs on.** The video ports are copied when the vblank is given;
  the palette, VRAM and the sprite list are read live over the next few milliseconds. MAME's picture is the memory at
  the vblank. The game mostly writes what is on screen in its vblank handler or late in its frame, and in Ymir the
  pictures are MAME's; on the console, with other timing, a write could be caught half done. The four single-frame
  layer faults of section 1 may be this, or the VDP2 registers written past the blank's end. Not established. A copy
  of the palette and the sprite list at the vblank (4 KB) would close two of the three; it costs the master time it
  does not have, so it waits for the speed work.
- The interrupts in mid-frame on the SH-2: `LAG_TEST=110` gives the game a second "blank" a frame at line 110, so
  every vblank is taken in mid-frame. 9,000 frames through both demos and back to the title, with and without the new
  rule: no stop, pictures by eye right. A run, not a proof.

## 5. V14

- **Two VDP1 lists.** A picture's commands go to the list VDP1 is not on as soon as they are converted; one word (the
  link of the local-coordinates command before them) names it, the upload's first write in the blank. The menu and the
  stop report draw after or over the list VDP1 is on.
- The interrupt rule, the exceptions, the NMI, the mask, the report (sections 3, 4). The report has two columns now.
- SPEED and the two tests on the CREDITS page (section 2).
- The loading screen: "R-Type Leo Loading v.14", blue letters (the owner).
- `GM_VER` in `main.c` is the version on the loading screen; the report's own line says V14.

Checked in Ymir (the console model): the attract mode to frame 12,000; the pictures at Ymir frames 4100, 6000, 6300,
7000, 7600, 10600 are MAME's to the pixel (0 differ), 3900 6 pixels, 11800 24; 4500 and 9000 fall on the frames of an
effect drawn every second frame. The menu, the CREDITS page and its X, RESUME by the pad. The stop report from a
master with its interrupts masked and from an illegal instruction.

Kit `work_claude\game_v14`.

## 6. What the console can tell

- BEST PILOTS and the lasers: whole, or still flickering.
- The CREDITS page after each demo (START held): `SPEED nn LOW nn`, then X for TEST 1, 2, 3 and the same again.
- If it stops: the report, both columns. `EXC M S` 000B0000 with `EXC PC` and `EXC SR` is the master found by the NMI;
  `IMS` and `IST` say whether the blank was masked or waiting; `WHY` says who saw what.
- A capture as before: the same tools read it in ten minutes.
