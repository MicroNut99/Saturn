# 06 - step 2: the translated code on Ymir's SH-2, in cycles (3 Dec 2026)

docs/04-05 counted SH-2 instructions on our own simulator. This round runs the same SH-2 build on Ymir's master SH-2
and counts cycles: Ymir models the SH-2's caches and the memory's access times.

## 1. How

- **Ymir** (github.com/ymir-emu/Ymir, `166a7fd`), its core library only
  (`cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DYmir_LIBRARY_ONLY=ON`, clang 18).
- **`tools/v33/sh2ymir.h`**: the same calls as our simulator, but each SH-2 instruction is Ymir's
  (`Saturn::StepMasterSH2`), cycles counted.
  - The program is in RAM-H at 0x06004000.
  - The V33's 1 MB is in the 4 MB RAM cart at 0x02400000 (`V33_AT`): the code and the V33's memory do not both fit in
    RAM-H's 1 MB.
  - The caches are on; the interrupts are masked.
- **The host's calls** (the I/O log, the interrupt schedule, the wait loop's skip) stay TRAPA calls handled by the
  checker, as on the simulator; their own cycles are not counted.
- **`tools/v33/ymir_build.sh`** builds the checker this way (`xcheck_ymir`, `-DXCHECK_YMIR`).
- **The BIOS:** the owner sent the Saturn BIOS files (3 Dec). This measurement does not boot one: the code is started
  at its own entry. The BIOS files stay out of the repository.

Two fixes the Ymir run needed:
- **A write outside the V33's RAM fast path** (`v33_wb_slow`) is now SH-2 code (`sh_glue.c`), not a host call, as it
  will be on the Saturn.
- **Each host call's TRAPA sits at an address 4n+2.** Ymir fetches instructions a longword at a time, so a jump made by
  the host to a 4n+2 address would run a stale half.

**Checked:** in all 13 windows, the Ymir run's registers at every interrupt are equal to the PC build's (and so to
MAME's, docs/04).

## 2. Cycles a frame

Ymir has two tables of memory access times:
- its default (2 cycles for RAM-H);
- a slower one in its source (8 cycles for RAM-H). Ymir's comment says the slower one passes a hardware test, but runs
  games slower than the machine in practice.

The real machine lies between the two. The checker's count is taken off, as in docs/04 (measured: a build that counts
twice).

| window (area) | Ymir's default timings | Ymir's slower timings |
|---|---|---|
| 29,552 (3) | **460,061** | 688,471 |
| 37,400 (4) | 453,217 | **701,147** |
| 61,680 (6) | 430,411 | 675,287 |
| 49,592 (5) | 412,946 | 627,894 |
| 6,029 (1) | 371,825 | 562,105 |
| 43,135 (5) | 334,468 | 486,922 |
| 53,648 (6) | 185,419 | 280,735 |
| 24,315 (3) | 175,744 | 265,096 |
| 33,362 (4) | 174,912 | 268,992 |
| 16,264 (2) | 173,159 | 260,317 |
| 3,704 (1) | 112,024 | 176,070 |
| 15,957 (2) | 111,887 | 182,893 |

The worst frame in each window, in SH-2 cycles. The master SH-2 has **about 477,000 cycles a frame**.

The same busiest window (area 3, 4 frames), in total:

| | |
|---|---|
| SH-2 instructions | 1,990,580 |
| cycles, Ymir's default timings, caches on | 2,644,214 (1.33 a cycle per instruction) |
| cycles, Ymir's default timings, caches off | 2,365,038 |

With 2-cycle memory, a cache miss costs more than it saves, so caches off comes out faster here.

## 3. What this means

- In the six busy windows (areas 1, 3, 4, 5, 6), the busiest frames need:
  - 0.96 of the frame with Ymir's fast table;
  - 1.47 of the frame with its slow table.
- The other frames need a third to a half.
- The arcade itself runs over its frame in its busiest moments (docs/02: up to 105 %), so a few slow frames would match
  the original. Still, the translated code has to get about 1.5 times faster to be safe on the console.

## 4. Next

1. The V33's RAM that the code uses most (SS-relative: 87 % of the memory accesses, docs/04) in a 64 KB array in
   RAM-H, the rest of the V33's 1 MB in the cart. SS is a constant, so the translator knows those accesses at build time.
2. Write code shared by several subroutines once, instead of copying it into each (docs/05: 3.46 MB). The hot code
   then fits in RAM-H.
3. Keep cutting instructions (docs/04 section 5).
4. The console decides: a Saturn build that boots (the BIOS, libyaul) and times a window with the FRT.

## 5. Tried: page E in RAM-H (`-DV33_EPAGE`)

Page E (0xE0000-0xEFFFF, where SS points) was moved into an array of its own in RAM-H, with the rest of the V33's 1 MB
in the cart (`rt.h V33_EPAGE`, `sh_build.sh` links it at 0x060F0000).
- It is still equal to the PC in all 13 windows.
- It runs slower in Ymir: the worst frame went from 460,061 to 481,156 cycles with the default table, and from 701,147
  to 759,882 with the slower one (the checker's count taken off as measured in the plain build).

Ymir's tables do not tell RAM-H from the cart:
- the default gives both 2 cycles;
- the slower one makes RAM-H (8) slower than the cart (4).

What is left is the cost of the extra test on every access that does not use SS. On the console the cart is the slow
one, so this question goes to the console. `V33_EPAGE` stays as an option, off.

Ymir decides whether the code is correct on a real SH-2 and how its caches behave. Where code and data should sit
needs the console.
