# 11 - faster code: first steps, and hand-written functions (4 Dec 2026)

Measured on the simulator (SH-2 instructions, the checker's count included) and in the console model (docs/10).
Every change below is checked: all 12 windows equal to MAME (the PC build), and the SH-2 build equal to the PC.

## 1. Changes

| | 29,552 (sim) | |
|---|---|---|
| docs/10's build | 1,472,093 | |
| **byte registers read and written as single bytes** (`rt.h GB`/`SB`) | | |
| **no address test on a write** (`rt.h wb`/`ww`; `V33_WCHECK` puts it back) | 1,439,313 | -2.2 % |
| **the sprite list builder and its caller written by hand** (`nat/`) | 1,359,170 | -5.6 % |

- **Byte registers.** The registers are 32-bit fields of the global struct with the high half zero, and the SH-2 is
  big-endian, so AL is the field's byte 3 and AH its byte 2. A byte register is now one byte load or store, not a
  mask and a shift.
- **Writes.** None of the 12 windows writes outside the RAM (0xC0000-0xFFFEF): `xcheck` with `-DV33_STATS`
  counts 0. The Saturn build no longer tests the address. The PC checker's bus still drops such a write, so a
  translation that made one would show there.
- **Measured with `V33_STATS`:** 3.5 % of word reads are at an odd address (1,089 of 30,998 in the busiest window),
  almost no word writes are. The odd test stays.

## 2. Registers in locals (tried, off)

`xlat.py --local <list>` keeps a function's registers in locals (loaded at its start, stored at calls, returns,
interrupt points and exits). For the sprite list builder it was 5 % slower: gcc keeps the registers in SH-2 registers
but has to spill others, and the global struct's fields cost one load each anyway. Kept as an option.

## 3. Hand-written functions (`tools/v33/nat/`, `xlat.py --native <list>`)

A function in the list is written by hand in `nat/<name>.c`. The translation stays beside it as `<name>_x`:
- the hand-written code keeps the registers in locals and computes no flags (they are dead at its returns);
- at each interrupt point, or near the checker's window end, it stores the registers and hands over to the
  translation at that point (`v33_resume`), which takes the interrupt and goes on exactly;
- a jump out of the function is handed over the same way, from a block where no flag is live;
- under the checker it adds the same instruction count, block by block (`NAT_COUNT`), so the interrupts land
  where MAME's did.

The first two: **3000:4285, the sprite list builder** (13 % of the busiest window), and **3000:41d7, its caller**,
which walks the object lists and calls it once per object (the builder is inlined into it). Together 248,746 SH-2
instructions in the busiest window before, 166,331 after.

The builder is called about 400 times in four frames with only one or two pieces each. Most of what is left is
memory accesses (about 35 for each object, 6 SH-2 instructions each), not the logic.

## 4. In the console model

The two changes together, all code in RAM-H (disc K, `tools/ymir/bench_run.sh`):

| window | F (docs/10) | K |
|---|---|---|
| 29,552 | 1,089,792 | 1,048,448 |
| 37,400 | 1,190,528 | 1,146,880 |
| 61,680 | 1,173,632 | 1,145,216 |

About 4 %: on the console most of a frame is cache misses, and these changes shorten the code that runs, not its
spread.

## 5. Where this leaves the project

The busiest frames need about 2.3 frames of the master SH-2 (the count taken off). The gains so far are a few
percent each. What could still give large steps:
- the cache: the code that runs in a frame is ~160 KB against a 4 KB cache, so most of it is fetched every frame.
  Less code per V33 instruction (a better code generator than C through gcc), and the hottest functions in the order
  they run;
- more functions by hand, with the memory accesses specialised (addresses known to be even, segment bases kept);
- the V33's RAM in the cart costs about a fifth: the game's working RAM in RAM-H once the code is smaller.
