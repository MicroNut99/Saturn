# 05 - step 2: the whole game's code (3 Dec 2026)

docs/03-04 translated the 8,529 instructions the 13 test windows run. This round finds how much code the whole game
runs, translates it all, and measures what that costs.

## 1. Which instructions the whole game runs

`tools/m1/coverage.lua` plays step 1's run (frames 1-66,700: the boot, the attract, all six areas, the ending) with the
debugger's trace on:
- every frame up to 120 (the boot);
- then one frame in every ten.

The trace (PS and the instruction, loops left out) goes through a fifo to `tools/v33/covpcs.py`, which keeps each
instruction and each way it was reached. 6,659 trace windows, 188.6 M lines, 18.5 minutes.

| | instructions |
|---|---|
| the 13 test windows (docs/03) | 8,529 |
| the whole run, sampled | 24,269 |
| both together | **24,724** |

The count still rose slowly at the end (24,042 at window 6,500, 24,269 at 6,659), so a few hundred more are likely:
code that runs in frames the sampling missed, and paths this run never takes (losing a life, the continue screen, the
high-score entry; the run has the cheats on). For those the Saturn build needs a fallback: MAME's V33 core
(BSD-3-Clause, already the checker's reference) compiled for the SH-2, run for any instruction the translation lacks.

`tools/v33/reach.py` (a recursive descent through the ROM from every place seen) finds 59,333 addresses that decode as
reachable code. Much of that is data decoded as code, so it is an upper bound, not a count.

## 2. All of it translated

- All 24,724 instructions translate (none left to MAME's core).
- The boot sets SS once (3000:0025, to E000). The translator now keeps that write and checks it against `--ss`.
- 1,679 subroutines, 9,522 blocks.
- The 13 windows, translated from the whole list, are still equal to MAME and to the blocks, as single instructions,
  as blocks, as functions on the PC and as the SH-2 build.

## 3. What it costs

| | the 13 windows' code | the whole game's code |
|---|---|---|
| instructions translated | 8,529 | 24,724 |
| SH-2 code (functions only, `--funcs-only`, -O2) | 840 KB | **3.46 MB** |
| the worst frame (area 3), SH-2 instructions | 340,000 | 369,000 |

The worst frame rises with the whole code: more callers make the flags' liveness more cautious, and there are more
interrupt points.

Also this round:
- an indirect call (the game's object handlers) is a switch over the targets the traces saw: 345,000 -> 340,000;
- `-Os` instead of `-O2`: 11 % smaller code, 6 % more instructions. Not used.

## 4. What this means

**The code does not fit in the Saturn's fast RAM.** The work RAM-H is 1 MB, and it also has to hold the program's
other parts. 3.46 MB of SH-2 code needs:
1. **Less code.**
   - 14,631 blocks are emitted for 9,522 different ones: a block shared by several subroutines is copied into each.
     A shared block as one function of its own takes that away.
   - About 140 bytes of SH-2 code per V33 instruction is a lot. The checker's count is not in the Saturn build, which
     helps; the rest needs measuring.
2. **The hot code in RAM-H, the rest elsewhere.** The 13 windows' 840 KB is the code a frame of play runs. The rest
   (the boot, the attract, the ending, code that runs once per area) can sit in the low work RAM (1 MB) or the 4 MB RAM
   cart, which are slower but rarely used.

Either way, the next measurement has to be on the Saturn itself (cycles, not instructions; the caches decide a lot
with this much code). Ymir needs a Saturn BIOS from the owner; it stays out of the repository.

## 5. Next

1. Shared blocks as functions of their own (less code), then measure size and instructions again.
2. Split hot and cold code by the coverage counts; link the hot code to RAM-H.
3. The fallback (MAME's core on the SH-2) for untranslated code.
4. The first Saturn build in Ymir (needs the BIOS) to measure cycles.
