# 17 - the game build on the PC, from the reset, against MAME's whole run (4 Dec 2026)

Until now every check started from a captured window. This round runs the whole game from the reset: the translation of
all of the game's code, on the board model the Saturn build will use, checked against MAME's whole run of step 1
(66,700 frames: the boot, the attract, all six areas, the ending; play_inputs.lua's play).

## 1. The tools (`tools/game`)

| file | what |
|---|---|
| `gamelog.lua` | MAME's whole run logged: every I/O read and write (port, data, mask, beam line, frame), every interrupt entry (vector, the PS:IP it returns to), MAME's frame ends; at every interrupt entry the registers, page E, VRAM and page F8 through a pipe to `snaphash` |
| `snaphash.c` | a state as checksums: the 13 registers and a CRC-32 per 4 KB (page E, VRAM, page F8); the stack's free 2 KB below SP zeroed first (interrupts at other places fill it differently) |
| `m92m.c / .h` | the board as the game build needs it (plain C, the Saturn's too): the interrupt controller (ICW1-4, the mask), the raster line (port 9Eh less 128), the video ports kept with the line of the interrupt that wrote them (for the picture), port 08h (the sound CPU's answer). Its interrupts come when the program waits for them (below) |
| `ghost.cpp` | the host: the translated whole game (xlat.py's C, `--blocks --idle 3000:078c,3000:070c --ss e000 --exit-dead`) from the reset, on `m92m`, MAME's reads replayed port by port, play_inputs' pokes where MAME made them; checks every interrupt's vector, the state at every vblank (registers, 33 checksums), every port write in its order |
| `tools/v33/nec_c.py` | MAME's V33 core made into plain C (`v33c.c`, generated): the Saturn's SH-2 compilers have no C++, and the game build needs MAME's core for code the translation lacks. In the host `V33C=1` uses it in place of the C++ one |

## 2. What the run showed

**The program waits in two loops, not one.** 3000:078C waits while the word at E0032 is 2 or more (the main loop a
frame ahead); 3000:070C waits until it is 0 (at scene changes: every frame shown). `xlat.py` / `shgen.py` take several
`--idle` places now (the hook stores IP first, so `v33_idle()` knows which).

**The boot's trace starts were not entries.** step 1's sampled trace began windows in the middle of loops (the boot's
RAM test); taken as subroutine entries they made the RAM test call itself (a C stack overflow). They are dropped: each
had another way in.

**Where MAME takes its interrupts.** Of 66,444 vblank interrupts, 105 come outside the wait loops (the boot's ROM check
with interrupts on, long scene changes); thousands of raster interrupts come in the middle of the main loop; a few
sound answers (IR3) come inside other handlers. The game build takes them at its wait loops or at its interrupt points:
the outcome is the same game, but not MAME's bytes at that moment. To check the translation exactly, the host gives
each of these at MAME's very instruction: from the interrupt before it, MAME's core runs the program instruction by
instruction until PS:IP, all registers and page E's first 4 KB are MAME's, and the interrupt is given there (registers
alone met earlier, in another frame, at scene changes). At the wait loops the board model gives them; MAME's vector is
compared with the model's.

**Code the coverage missed.** The run reaches instructions step 1's sampled trace never saw (4,212 by frame 37,500:
the end of the boot's ROM check, object handlers). They run on MAME's core; the host writes what it ran
(`COVOUT=`) and it goes into the next translation (`game2`: 28,936 instructions, 1,900 subroutines).

**A call made from untranslated code.** A subroutine's translation stores at its return only the flags its known
callers read; a caller the translation lacks may read others (here an object handler testing CY after a far call). So
a CALL the fallback makes runs on the core to its return. The Saturn's fallback must do the same.

## 3. Result

With these, **the host equals MAME at every vblank from the reset to frame 37,489** (37,236 vblanks, 96,410
interrupts, 14,852 of them given at MAME's own instruction; every port write as MAME's). The 27 other differences are
transient, at raster interrupts given at MAME's instruction: there the register match can come a turn early in a loop
that keeps its count in memory, and the next vblank is equal again.

At frame 37,490 the run parted: the call from untranslated code above. With the rule in place the run goes on past it
(the whole run's result: next round).

## 4. Next

1. The whole run equal to MAME (the coverage made whole; any fault left found by a window at that frame:
   `xcheck` of the whole game's code instruction by instruction, blocks, functions).
2. The Saturn game build: master SH-2 the translated code (`shgen.py` game build of the whole coverage, hot code in
   RAM-H, the rest in the cart), `m92m.c`, `v33c.c` as the fallback; slave SH-2 the picture (`satconv.c`, docs/16)
   from the game's own video state; the pads; the sound CPU's answers.
