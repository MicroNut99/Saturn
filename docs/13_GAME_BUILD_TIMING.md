# 13 - the game build's timing, and smaller code (4 Dec 2026)

docs/12's figures include the checker's count. The game will not have it, so this round builds the code the way the
game will run it and times that in the console model (docs/10). It also makes the code smaller where measurements
allow.

## 1. The game build (`SHGEN_GAME=1`)

- **No count.** shgen.py without `--count`: no instruction count at each block, no stop test. That is about a fifth
  fewer instructions and 100 KB less code.
- **Interrupts by a flag.** The pending flag (`v33_irq_flag`) is the state struct's byte 81, beside `no_int` at 80.
  An interrupt point is one word read and a test: `mov.w @(80,gbr),r0; tst r0,r0; bf`. The Saturn's interrupt
  handler sets the flag.
- **Timing it** (`tools/bench`, `EXTRA=-DBENCH_GAME`). The window's next interrupt is raised when the game reaches its
  wait loop (3000:078C), so a frame is the work from one interrupt to the wait. The interrupts no longer come where
  MAME took them, so the window's port reads are replayed port by port (each port's reads in their order).

All 12 windows run to their last interrupt this way, with no fallback and no port read missing (`OK` below).

## 2. Smaller code

Each change is checked in all 12 windows against the PC build (count build, docs/12's check).

| | 29,552 (sim, count build) | code |
|---|---|---|
| docs/12 (page E in RAM-H) | 1,145,329 | 667 KB |
| no 64 KB clean-up after a small displacement or a push / pop | 1,108,549 | 656 KB |
| each block's end uses xlat's live-out rule (docs/12's `--exit-dead` had reached only the blocks' starts) | 1,058,877 | 635 KB |
| no odd test for a fixed address (its parity is known) | 1,047,334 | 618 KB |
| indirect calls remember their last target (one compare, then the call) | 1,039,810 | 618 KB |

**The wrap, measured.** The PC build, instrumented at each address computation, over the 12 windows:
- 282,195 address computations, 6,440 of them wrap past 64 KB;
- every wrap has a 16-bit displacement (tables such as `[BW-9650]`);
- none of the 276,000 with a small displacement (-128..127) or none wraps.

So a register plus a small displacement is no longer cleaned to 16 bits, unless the register may hold junk above
(`--wrap` puts the clean-up back). The stack is at ~0xEFxx, so a push or pop never wraps SP either.

## 3. The game build in the console model

The busiest frame of each window, SH-2 cycles (a frame in the 320-pixel modes is ~447,000):

| window | 29,552 | 37,400 | 61,680 | 49,592 | 6,029 | 43,135 | 53,648 | 24,315 | 33,362 | 16,264 | 3,704 | 15,957 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| busiest frame | 413,184 | 506,752 | 508,928 | 417,280 | 306,432 | 292,736 | 187,520 | 173,312 | 192,128 | 396,544 | 127,104 | 160,000 |
| mean | 388,992 | 475,136 | 397,056 | 358,784 | 283,392 | 246,912 | 182,144 | 168,576 | 189,056 | 76,288 | 120,320 | 32,128 |

- **Ten windows fit a frame.** The two busiest (37,400 and 61,680) need about 13 % more.
- In MAME the arcade's own CPU is busy 105 % of a frame at worst (docs/02). Those scenes slow down on the arcade too,
  and here they would slow down a little more.

Where the time goes, from the model with memory made free region by region (37,400, before the last two changes,
555 k):

| | cycles |
|---|---|
| the instructions | ~309 k |
| code misses in RAM-H | ~200 k |
| the V33's data (page E in RAM-H, the rest in the low work RAM) | ~45 k |

The 4 KB cache holds little of the ~60 KB of code a busy frame runs: the object loop calls a different handler for
each object, so most lines are fetched several times a frame. A byte less on a path that runs is close to a cycle
less of misses, so code size is the lever.

## 4. What is left to try, by estimate

- **Odd tests on word accesses through a register** (2 SH-2 instructions each, ~3 % of the instructions, and most of
  the cold code). About 28 % of them repeat a test already passed in the same block on the same register. Removing
  those needs a second, checked copy of the block's rest.
- **Calls:** ~20 SH-2 instructions per call and return (IP pushed, the level on the C stack, the return checked).
- **The hottest functions by hand in SH-2 assembly.** The sprite list builder is 9 % of the instructions in 37,400.
- Hiding the odd test behind the SH-2's own address error is not taken. Ymir does not model it, and the manual says
  a misaligned access's data "cannot be guaranteed", which is unsafe for writes.

## 5. Next

Step 3, the picture, on the slave SH-2. The game build is close enough to a frame to start; the work above goes on
beside it.
