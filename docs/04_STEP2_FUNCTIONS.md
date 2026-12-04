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
- **Interrupts** are taken where the blocks took them: at the start of a block with no live flag, once one is due.
- **The wait loop** (3000:078C, `cmp word ss:[32h],2`) is marked (`--idle`). The PC checker skips its turns to the next
  interrupt; the Saturn will wait there.

## 2. Where the state lives

- **The V33 registers** stay in the global struct (`rt.h`, the default). Copying them in and out at every call cost more
  than it saved (measured: 2.54 M SH-2 instructions with the copy, 2.34 M without, the busiest window).
- **IP and the flags** are in each function's local copy, so gcc drops the dead flag values and folds the jumps.
  A function loads and stores only the fields it touches. A call stores a flag only if the callee or the code after
  the call can read it.
- **SS is a constant (`--ss e000`).** The program never writes SS (the translator checks it), so an `[bp+n]` address is
  `0xE0000 + offset`. 8,184 of the 9,402 memory accesses in the code use SS.
- **The V33's 1 MB** is linked at a fixed address, with the first 64 KB (ROM) again after it. An address is a segment
  base plus a 16-bit offset, so it is always below 0x110000 and needs no wrap. A write past 1 MB goes to the slow path.

## 3. Checked

The 13 windows of docs/03 (all six areas, 1.48 M instructions), three ways:
- **Functions against blocks**, with the same interrupt rule (`xcheck FUNC=1` against `POLICY=1`): every register equal
  at every interrupt and at the end, in all 13.
- **Against MAME's memory at the end:** 0-15 bytes off, all below the stack pointer (dead: what an interrupt pushed
  while the game waited in its loop, one turn apart from MAME's).
- **The SH-2 build** (`sh_build.sh` with `FUNC=1`, on `sh2sim`, `xcheck SHF=<dir>`): equal to the PC build in every
  window.

## 4. What it costs on the SH-2 (sh2sim, measured)

The PC checker's build counts V33 instructions for the interrupt schedule; that count is not in the Saturn build.
Its cost is measured (a build that counts twice, `COUNT2=1`) and taken off.

| window (area) | frames | worst frame | mean |
|---|---|---|---|
| 29,552 (3) | 3 | **464,044** | 452,044 |
| 37,400 (4) | 3 | 463,136 | 441,134 |
| 61,680 (6) | 3 | 421,339 | 394,642 |
| 49,592 (5) | 3 | 418,399 | 357,597 |
| 6,029 (1) | 3 | 366,376 | 344,484 |
| 43,135 (5) | 3 | 357,127 | 293,426 |
| 53,648 (6) | 3 | 185,174 | 182,433 |
| 16,264 (2) | 15 | 178,142 | 88,761 |
| 33,362 (4) | 3 | 176,819 | 173,819 |
| 24,315 (3) | 3 | 175,513 | 167,845 |
| 3,704 (1) | 3 | 113,701 | 107,488 |
| 15,957 (2) | 15 | 108,357 | 30,482 |

SH-2 instructions a frame, the wait loop left out. **The worst frame: 595,000 with the blocks, 464,000 now.**

The SH-2 code is 2.2 MB (the functions, the blocks and the single instructions are all in it).

## 5. Where it stands

464,000 instructions is under the ~477,000 cycles a frame, but an instruction is not a cycle: the caches and the
memory waits add to it, and only the Saturn (Ymir, then the console) can say how much. The busiest frames are the ones
where the arcade itself is at 90-105 %. The other frames need half or less.

What comes next, in order:
1. Interrupt checks only at loop heads and function starts (now at every block).
2. The registers as 32-bit fields (one load, no zero-extend, any SH-2 register).
3. The code smaller: the Saturn needs only the functions (every block is in one now), not the blocks and single
   instructions the PC checker uses.
4. Then the first Saturn build (libyaul) with this code and a timer, in Ymir, to measure cycles, not instructions.
