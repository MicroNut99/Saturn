# 31 - V12 on the console; game V13: the picture in step, and checks for what was not found (5 Dec 2026)

The owner's 60 fps capture of V12 on the console (258 s: the load, the title, three demos, the stop report) and his
three points: "all levels have problems", "crashes at the end", "add Ported by MicroNut99 at the bottom of the options
screen". The attract mode now runs at speed on the console (docs/29's cure held).

## 1. What the capture shows

| seen | what it is | state |
|---|---|---|
| the status bar a line down for runs of frames (the scores' last line off the picture: "1AAA" for "1000") | NBG2's split, a register write at a timer interrupt, made a line late (section 3) | cured in Ymir; the console to say |
| in the third demo, 22 s in, a row of white dots in the sky's first dither row, there until the stop | one tile's cell in VDP2 VRAM with bit 15 of its words clear (section 5) | **not found**; V13 checks for it |
| the stop report, 25 s after the dots: V33 PS:IP 0000:62FF, master at 1 (the program), no fallback running | the master in the translated program, no frame in 3 s (section 6) | **not found**; V13 reports where |
| 86.6 % of the program's frames in time (Ymir's console model: ~98.8 %) | the console's master is slower than the model has it | open |

Two things in the capture were first taken for faults and are not:

- BEST PILOTS shows "T10700" and "FUMTN": MAME shows the same - the game's font.
- The last line of the picture is at the capture's edge (the capture shows the Saturn's lines 0-238).

## 2. Found on the PC: the sprites were a frame behind the layers

Ymir's pictures of the attract mode against MAME's snapshots of the same run (`tools/ymir/attcmp.py`: the nearest MAME
frame, the pixels that differ): the layers were equal, the moving sprites were not. VDP1 shows a list a frame after it
is written - it draws into the buffer shown next - while the layers' scroll, written at the same blank, shows at once.
So every picture had its sprites from the frame before. (NBG2's scroll was a frame late too: it goes through the
master's blank interrupt, which reads what the slave stored a blank before.)

**The cure (`main.c`, `upload()`):** a picture's VDP2 part is kept for a blank.

- At the blank a picture is uploaded: its VDP1 list, NBG2's scroll (for the master's interrupt), and the VDP2 part of
  the picture *before*.
- The line scroll tables are two a layer in VRAM (`LST0` / `LST1`, + 0x800): a picture's is written at once to the one
  not shown; the next blank writes its address.
- Kept: each layer's raster parts (satconv's `lpart`, 80 bytes - NBG3's scroll and the line windows come from them)
  and the colours as read.
- When no new picture comes with the next blank, the slave writes the kept part in that blank from its wait loop.
- The menu waits for the kept colours before it writes its own; the stop report drops them.

## 3. Found on the PC: an upload longer than the blank

With every part to write, an upload was ~45,000 cycles; the blank is ~41,000. The colours were written first
(~20,000) and the scroll registers after them, so now and then NBG3's scroll was written after the picture had begun.
VDP2 takes a scroll written then as that line's: the layer some lines down for a frame.

**The order now:** NBG3's scroll, the layers on and off, the table addresses, VDP1's list - all within ~8,000 cycles
of the blank's start - then the colours. The tables are no longer written in the blank at all (section 2).

## 4. The status bar a line down

Only NBG0 and NBG1 have a line scroll table. PF1's front tiles were NBG2, and PF1 is the playfield the game splits at
the status bar (line 231: map page 3, scroll Y 0x298). NBG2's split is a write to its scroll registers at a timer
interrupt, in the blank before the split's line (~300 cycles long). In the capture the bar is a line down for runs of
frames: the write came after that blank.

Three things tried on the way and dropped, each for a measured reason:

- **PF1's front on NBG1, PF2 on NBG2.** PF2 has raster parts of its own in the desert (a split at line 48 and more):
  11,000-12,000 pixels off in two of Ymir's pictures. PF2 needs the table.
- **PF1's back on NBG2.** PF1's back and PF2 have the same priority number and PF2's front dots one above (VDP2's
  special priority replaces the number's lowest bit), so PF1's back must be the lower-numbered layer of the two.
- **The write a line early, in the line itself.** Ymir draws a line at its end: the bar a line up there. Where in a
  line VDP2 takes the registers is not known, so the write stays in the blank.

**What was done:**

- **PF1's group 2 tiles are on NBG0 now**, with VDP2's special priority bit per character (`SFPRMD` 0x0009): a
  priority number up, as PF2's front dots. Group 2 is "all pens in front of the sprites"; the status bar is 80 such
  tiles in every capture window. NBG0 has the line table, so the bar's place no longer depends on any interrupt. The
  order of everything on the screen is as it was (the PC model: 0 pixels off in all 26 windows).
- NBG2 keeps group 1's pens 8-15 alone. Its split is still a timer write, but the timer now fires a line early and the
  handler waits in a loop for the split's own blank: the writes are a few instructions after it, with no interrupt to
  enter first. (Checked in Ymir with the status bar put back on NBG2 for the test: 0 pixels off.)

## 5. The dotted row: one tile's cell with bit 15 of its words clear

The row is the sky's first dither row (tiles 0x7159 / 0x715A, palette 0x14): lines "87878787 / 78787878" over a solid
7. On the console the pixels at x = 0 and 4 of the two "8787" lines are pen 0, which NBG3 draws (palette 0x14's colour
0, a light grey). Those four pixels are the top nibbles of the cell's four 16-bit words that have bit 15 set. Every
cell of the row that names the tile shows it, from the moment the row scrolled in to the stop 25 s later.

- MAME with the ship held at the top of that stage (`0xE21D7` = 3, ~3,000 frames in the clouds): no dots.
- Ymir, the same demo: no dots. The PC model on a capture of that scene: 0 pixels off.
- Nothing in satconv works on 16-bit words; the tile is in the cart (G.BIN), read by the slave through its cache -
  the four words are in one cache line - and written to VDP2 VRAM as longwords.

So the cell was made from wrong data once, on the console only: a bad read of the cart, a bad write to VRAM, or cart
memory that had changed. Which is not known. The stop came 25 s later in the same demo; the master runs code from the
same cart.

## 6. The stop

V33 PS:IP 0000:62FF is where a far call to 3000:D50F returns, in an object's state routine; the last fallback was
3000:D42F, an `lret` that MAME's attract mode runs too. The master was in the translated program with no wait loop
and no interrupt taken for 3 s. Ymir does not stop there, nor with its memory slowed 3, 6 and 12 times.

**A fault found while reading for it - not its cause, cured all the same.** The game build passes `--exit-dead` to
the translator (docs/12): on a way out to code the traces never ran, no flag was stored. That rule is from before the
build had a fallback. Now MAME's core runs that code, on whatever flags the V33's state last held.

- Every flag kept at such ways out: + 13 KB in RAM-H, + 38 KB in the cart (643,400 / 1,482,360 bytes against 630,432 /
  1,444,404). Neither has the room (11.6 KB, 8 KB).
- **`xlat.py` now reads that code** (it is decoded, not translated: up to 24 instructions from each way out, as blocks
  of one instruction in the liveness) and keeps the flags it reads before it writes them. At a return, an indirect
  jump, or past the 24: every flag. 763 such ways out; flags live on 222 (86 of them a flag or two the unseen code
  really reads, the rest a return or the limit); + 1.3 KB in RAM-H, + 4.1 KB in the cart. `--exit-dead-old`: the rule
  as it was.
- The PC check over all six MAME logs is as before: every interrupt, 0 vectors off, the transient raster states as
  docs/23 has them (`glog2` 27, `glog3` 0, `glog4` 1; `glog7` 4, `glog5` 36, `glog6` 34).
- It is not the stop's cause: the code on that path (3000:D3FF-D42F, "the nearer player is player 2") starts with a
  `cmp`, and MAME's attract mode runs it 76 times.

Two limits of the PC check, found on the way and written down here because both hide what only the console does:

- `ghost` gives each interrupt where MAME took it (`V33_HOST_AT`). The Saturn's own rule - the board's interrupts at
  the wait loop, or with the next blank when the program is late - is checked only by Ymir's runs. In MAME's logs the
  blank's interrupt is always taken at the wait loop: **MAME's game is never late; the console's is, in 13 % of its
  frames.** A blank's interrupt in the middle of the program's frame is a case no log has.
- The sound board's answer to command 0x20 (sent every 3,401 frames) comes 4-60 lines after it in MAME, in the middle
  of the frame; here it comes at the next wait loop, or with a late blank. (The MD+FX port's core hung when its answer
  came in the same clock: its docs/36.) The stop is not at such a command (the last one was 11 s before).

## 7. Game V13: the checks

- **Every new cell** (`satconv.c`, `SC_VERIFY`): its source is read twice, through the cache and past it, and the
  cell is read back from VRAM after it is written. A read or a write that does not agree is done again and counted.
  This also cures a cell made wrong once, if that is what the dots were.
- **The memory's sums** (`main.c`, `gm_mem_check`): a sum for each 64 KB of the program in RAM-H, the V33's ROM in
  RAM-L, COLD.BIN and G.BIN in the cart (87 blocks; none of it is ever written). At the load they are held against
  the build's own (`sums.py` -> SUMS.BIN): "MEMORY RIGHT", or "MEMORY BAD" with the count and the first block, held
  10 s. They are made again for the stop report and for the menu's CREDITS page.
- **The stop report** has 20 lines now: the master's SH-2 PC and PR at the last blanks (`game.map` of the kit's build
  names the function), MEMORY CHANGED (bit 31: summed; the blocks that differ << 16; the first one's address >> 16),
  CELL READ BAD, CELL WRITE BAD, LOAD BAD, STACK LOW (the lowest word of the master's stack ever used: `jo_main`
  lays a pattern over 0x060FBC00-0x060FFC00; 060FBC00 there is a stack that ran out).
- **CREDITS** shows `MEMORY <changed> <cell reads bad << 16 | writes bad>` a second after it opens.

MAME writes nothing to the ROM's addresses in the attract mode (a write tap over 22,000 frames); the translated
program has no write test, so a write there on the console would change the ROM's image. The sums would show it.

## 8. Also

- The options screen ends with PORTED BY MICRONUT99 (the owner).
- The loading text is black when the loading picture is there (the owner).

## 9. Checked

- The PC model (`m92ref M92_SAT=1 M92_SRC=1`, the game's pack): 0 pixels off in all 26 capture windows, with and
  without `SC_VERIFY`.
- Ymir against MAME's snapshots of the attract mode (`attcmp.py`), the pixels that differ:

  | Ymir frame | before | V13 |
  |---|---|---|
  | 3500 | 919 | 454 (the two ships' blink: MAME white, here not - the colours' frame, as before) |
  | 3900 | 10,142 | 0 |
  | 4300 | 1,008 | 0 |
  | 5650 | 0 | 0 |
  | 5900 | 856 | 0 |

- The attract mode with no input, 24,000 Ymir frames in the console model: 21,730 of the program's frames in 22,000
  blanks, 21,166 pictures, the fallback 49,253 instructions, no stop. Converting a picture 173,000 cycles, the upload
  30,000. The kit's build (with section 6's flags and the stack's pattern), 14,000 frames, through the third demo and
  back to the title: 11,603 frames in 11,910 blanks, no stop; 0 pixels off MAME at the four frames a snapshot matches.
- The loading screen (MEMORY RIGHT), the options page, the CREDITS page (MEMORY 00000000 00000000) and the stop
  report (`STALL_TEST`: 20 lines, MEMORY CHANGED 80000000, STACK LOW 060FF9A8 - 600 bytes of the 16 KB) seen in Ymir. The timer's handler in Ymir: 9 reads of the blank's flag until the blank is over, 44
  until the next one.

Not run again: `SC_VGEN_CHECKALL` and `UPCHECK` (`sp.sh`) - `UPCHECK`'s test of the colours is gone with the kept
colours; its test of the tables reads the table shown.

## 10. The audit (the owner: "have you audited this project yet?")

Not as a whole before this round: after V10 only what that run showed was gone through. Begun now, the hand-overs
first - where the translated program gives way to the fallback or to an interrupt, and what the V33's state holds
there:

- **Done:** the flags on a way out to unseen code (section 6, cured); the dispatcher, the nested dispatcher and the
  interrupt entry (`rt_run.c`), the fallback and the real-time interrupts (`glue.c`), the board (`m92m.c`), read for
  what is stored and what is assumed - nothing else found wrong; the two limits of the PC check above; the upload
  (sections 2-4).
- **Not yet:** `shgen.py`'s code generation line by line (its returns, calls and resume entries are read; its
  instruction forms are checked only by `xcheck` in 12 windows and by Ymir's pictures); an indirect jump to a target
  the traces never saw (its flags are still as at the targets seen); `menu.c`, `save.c`, `snd.c`, `satconv.c` beyond
  what this round changed; the pack and build tools.
- **The gap that matters most:** no PC run gives the translated program an interrupt where the console does (a blank
  in mid-frame). A `ghost` mode that takes MAME's vblank late, at interrupt points of the translation, against MAME's
  core doing the same, would test it. Not built.

## 11. For the console

1. The loading screen: MEMORY RIGHT, or MEMORY BAD and its numbers.
2. The status bar: does it still move a line? The sprites against the ground while the screen scrolls.
3. If it stops: a photograph of the report (it is drawn twice: the second, a second or two later, has MEMORY CHANGED
   with its first digit 8). If the dots come back: the CREDITS page (START held), its MEMORY line.
4. Any time: the CREDITS page - F, P, V and the MEMORY line.

## 12. Kit

V13: `S:\!\Saturn\work_claude\game_v13\`. The loading screen and the report say V13.
