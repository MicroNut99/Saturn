# 04 - step 2 continued: each subroutine as one C function (3 Dec 2026)

docs/03 ended with the blocks: 595,000 SH-2 instructions in the worst frame against the master SH-2's ~477,000 cycles.
This round turns the blocks into functions and measures again.

## 1. What changed in the translator (`xlat.py --blocks`, `write_funcs`)

- **A subroutine is one C function** `F_<address>_<segment>`. Its blocks are labels; a jump inside it is a `goto`.
- **Where a function starts:** a call's target, an interrupt handler, an indirect call's target seen in the captures.
- **A call is a C call.** The V33 stack still gets the return address. When the callee returns, the place it came
  back to is checked against the return address.
  - A callee that returns past data after its call (the game does this): the other places seen in the traces are
    known, and the code goes on there.
  - A callee that comes back somewhere else (the game's far-call trampoline at 0:3D8A returns through a pushed address):
    the dispatcher runs nested (`rt_run.c v33_nest`) until the V33 stack is back above the call; then the check.
- **A return is a C return.**
- **Anything else unexpected** (an indirect jump to code outside the function) returns up to the dispatcher, which goes
  on from the state's PS:IP.
- **The dispatcher (`rt_run.c`)** calls a function where one starts. Elsewhere it enters the function that holds that
  block at that block (`v33_resume`). Blocks no function reaches (the main loop, code entered by a return) get
  functions of their own. Dispatches in the busiest window: 7,195 at first, 227 now.
- **Interrupts** are taken at a function's start or a loop's head (a jump back to it), where no flag is live, once
  one is due (553 places; docs/03 took them at every block with no live flag). The blocks take them at the same places,
  so the two are checked against each other (`--irq-all`: the old rule).
- **The wait loop** (3000:078C, `cmp word ss:[32h],2`) is marked (`--idle`). The PC checker skips its turns to the next
  interrupt; the Saturn will wait there.

## 2. Where the state lives

- **The V33 registers** stay in the global struct (`rt.h`, the default), as 32-bit fields (one SH-2 load, no
  zero-extend; the translator writes `+=`, `-=`, `--` with a cast so a value stays below 0x10000). Copying them in and
  out at every call cost more than it saved (measured: 2.54 M SH-2 instructions with the copy, 2.34 M without, the
  busiest window). The mode flags (IF, DF, TF) and the interrupt hold are global too.
- **IP and the six flags** are in each function's local copy, so gcc drops the dead flag values and folds the jumps.
  A function loads and stores only the fields it touches.
- **A flag is stored only where it can be read:**
  - at a call, if the callee or the code after the call can read it;
  - at a return, if the code it can return to can read it (where the traces saw it go, and after every call to the
    function; 324 of 586 returns store no flag);
  - at an interrupt point, never (no flag is live there by the rule above).
- **SS is a constant (`--ss e000`).** The program never writes SS (the translator checks it), so an `[bp+n]` address is
  `0xE0000 + offset`. 8,184 of the 9,402 memory accesses in the code use SS.
- **The V33's 1 MB** is linked at a fixed address, with the first 64 KB (ROM) again after it. An address is a segment
  base plus a 16-bit offset, so it is always below 0x110000 and needs no wrap. A write past 1 MB goes to the slow path.

## 3. Checked

The 13 windows of docs/03 (all six areas, 1.48 M instructions), three ways:
- **Functions against blocks**, with the same interrupt rule (`xcheck FUNC=1` against `POLICY=1`): every register equal
  at every interrupt and at the end, in all 13.
- **Against MAME's memory at the end:** 1-25 bytes off, all below the stack pointer (dead: what an interrupt pushed,
  taken a few instructions from where MAME took it).
- **The SH-2 build** (`sh_build.sh` with `FUNC=1`, on `sh2sim`, `xcheck SHF=<dir>`): equal to the PC build in every
  window.
- The single instructions and the blocks are still equal to MAME instruction for instruction (docs/03's checks).

## 4. What it costs on the SH-2 (sh2sim, measured)

The PC checker's build counts V33 instructions for the interrupt schedule; that count is not in the Saturn build.
Its cost is measured (a build that counts twice, `COUNT2=1`) and taken off.

| window (area) | frames | worst frame | mean |
|---|---|---|---|
| 29,552 (3) | 3 | **344,874** | 335,542 |
| 37,400 (4) | 3 | 340,962 | 328,619 |
| 61,680 (6) | 3 | 328,655 | 300,076 |
| 49,592 (5) | 3 | 311,291 | 265,225 |
| 6,029 (1) | 3 | 275,074 | 258,550 |
| 43,135 (5) | 3 | 255,737 | 213,059 |
| 53,648 (6) | 3 | 137,049 | 134,806 |
| 33,362 (4) | 3 | 130,083 | 128,302 |
| 24,315 (3) | 3 | 129,915 | 124,852 |
| 16,264 (2) | 15 | 127,220 | 65,691 |
| 15,957 (2) | 15 | 84,699 | 22,704 |
| 3,704 (1) | 3 | 83,611 | 78,667 |

SH-2 instructions a frame, the wait loop left out. Step by step, the worst frame:

| | worst frame |
|---|---|
| docs/03, the blocks | 595,000 |
| each subroutine a function, the registers global, SS a constant, no wrap | 464,000 |
| interrupt checks only at function starts and loop heads | 417,000 |
| the registers as 32-bit fields | 409,000 |
| no flag kept for an interrupt point or the checker's count | 371,000 |
| the mode flags global | 359,000 |
| a return stores only the flags live where it goes | **345,000** |

The SH-2 code is 2.0 MB (the functions, the blocks and the single instructions are all in it).

## 5. Where it stands

345,000 instructions is 72 % of the ~477,000 cycles a frame, but an instruction is not a cycle: the caches and the
memory waits add to it, and only the Saturn (Ymir, then the console) can say how much. The busiest frames are the ones
where the arcade itself is at 90-105 %. The other frames need half or less.

Where the instructions go now (area 3, 4 frames, the checker's build): the instructions' own work 41 %, reading and
writing the V33's memory 18 %, the checker's count (not on the Saturn) 17 %, calls and returns 14 %, the dispatcher and
the indirect calls' lookup 4 %, the interrupt checks the rest.

What comes next:
1. The code smaller: the Saturn needs only the functions (every block is in one now), not the blocks and single
   instructions the PC checker uses.
2. An indirect call (the game's object handlers) as a switch over the targets seen, not a hash lookup.
3. The first Saturn build (libyaul) with this code and a timer, in Ymir, to measure cycles, not instructions. Ymir needs
   a Saturn BIOS from the owner (never committed).
