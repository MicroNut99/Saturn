# 03 - step 2: the V33 program translated, checked against MAME (3 Dec 2026)

## 1. The reference: MAME's V33 on its own

`tools/v33/v33.h` / `v33.cpp` are MAME 0.264's nec core (`mame/`, unchanged, BSD-3-Clause) in a class with no MAME
around it.

`tools/m1/capture.lua` takes windows of the game from MAME:
- the registers and the CPU's memory at a frame;
- every instruction with the registers before it (the debugger's trace);
- every I/O read and write in order;
- the memory at each frame's end.

The play is step 1's, with its pokes stopped inside each window: MAME's writes between frames are not in the CPU's own
history.

`lock` runs the core on a window: **10 frames from frame 3,700, 275,257 instructions, every register before every
instruction, every I/O access and the memory at the end equal to MAME's.**

## 2. The translator

`tools/v33/xlat.py` turns each instruction at a PS:IP into C that does what MAME's core does:
- the same flag values (MAME's way of keeping the flags: a value per flag, `rt.h`);
- the same memory accesses in the same order;
- the decoding (ModRM, displacements, immediates, segment prefixes) done at translation time.

The instruction list comes from the captures' traces (`pcs.py`). An instruction it does not translate falls back to
MAME's core; none in the windows do now (DAA, the last, is translated).

`--blocks` cuts the instructions into blocks:
- **Where a block starts:** where the traces entered an instruction other than by running on from the one before it,
  or where a jump in the list leads.
- **Where it ends:** at a jump, a call or a return.
- **State:** a block works on a local copy of the state and loads and stores only what it uses.
- **Flags:** a flag's last value is stored only if it is live after the block (liveness over the blocks; a return or
  an indirect jump counts as all live). An interrupt is taken only at the start of a block where no flag is live, so
  a dead flag's value never matters.

## 3. Checked against MAME (`xcheck`): 13 windows, every area, 1.48 million instructions

| window (frame) | area | instructions | interrupts | each instruction as its own function | as blocks | as blocks, the SH-2 build on `sh2sim` |
|---|---|---|---|---|---|---|
| 3,700 (10 frames) | 1 | 275,257 | 20 | equal | equal | equal |
| 3,704 / 6,029 (4 frames each) | 1 | 110,012 / 111,000 | 8 / 8 | equal | equal | equal |
| 15,957 / 16,264 | 2 | 108,932 / 104,469 | 20 / 20 | equal | equal | equal |
| 24,315 / 29,552 | 3 | 110,194 / 110,402 | 8 / 8 | equal | equal | equal |
| 33,362 / 37,400 | 4 | 110,045 / 107,902 | 8 / 8 | equal | equal | equal |
| 43,135 / 49,592 | 5 | 115,661 / 108,965 | 8 / 8 | equal | equal | equal |
| 53,648 / 61,680 | 6 | 110,506 / 108,459 | 8 / 8 | equal | equal | equal |

"Equal" means every register before every instruction (block mode: before every block; a flag dead at that point may
differ), every I/O access, and all memory at the window's end. Per window: 8,529 different instructions, 2,986 blocks
(2.9 instructions each).

`sh2sim.h` is a small SH-2 interpreter. The SH-2 build (sh-elf-gcc 13.2 `-O2 -m2`, big-endian) runs the blocks in
xcheck and is checked the same way, and the interpreter counts its instructions exactly.

## 4. What it costs on the SH-2 (measured, sh2sim; the wait loop left out)

| | SH-2 instructions per V33 instruction | the busiest window (area 3, 26,732 V33 instructions a frame) |
|---|---|---|
| the first build | 30 (each block finding the next: 20 more a block) | 777,300 a frame |
| the V33's memory as one block, the bytes of each word swapped (an even word is one load) | **16 in the blocks, 22 with finding the next** | **594,842 a frame** |

The master SH-2 has about 477,000 cycles a frame. Not there yet. What comes next, in order:
1. **Each V33 subroutine as one C function** (the blocks inside it as labels):
   - the registers stay in the SH-2's registers between blocks;
   - a jump inside goes straight to its label;
   - a call is a C call, checked when it returns.
   The cost of finding the next block (about a quarter of the cost now) and most of the loads and stores between blocks
   go away.
2. Then measure again. The code is 1.5 MB for 8,529 instructions; it has to get smaller too (1 MB of HWRAM; the 4 MB
   cart for the rest).
