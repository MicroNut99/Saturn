# 10 - V5 on the console, and a model of the console in Ymir (4 Dec 2026)

## 1. V5 on the console (the owner's photos, 3-4 Dec)

The busiest frame in SH-2 cycles, two of the twelve windows (a frame is ~447,000):

| disc | the V33's memory in RAM-H | code in RAM-H | 29,552 | 37,400 |
|---|---|---|---|---|
| A | none | 400 KB (97 % of the cycles) | 1,148,832 | 1,274,752 |
| B | 64 KB (page E) | 300 KB (93 %) | 1,117,088 | 1,365,536 |
| C | 128 KB | 240 KB (89 %) | 1,302,656 | 1,551,936 |
| D | 192 KB | 200 KB (86 %) | 1,365,440 | 1,659,968 |
| E | none | none (all in RAM-L) | (2,908,928) | (3,473,312) |

All 60 runs were OK.
- **Each step that moves code out of RAM-H is slower.** The code's place matters more than the data's.
- **E's figures wrapped.** The disc's timer (the FRT at the clock / 32) is 16 bits, so it wraps at 2,097,152 cycles
  between two interrupts. E's busy frames are longer than that and read short. The photo shows 811,776 and 1,376,160
  for these two windows; the table adds 2,097,152. Its quiet windows did not wrap: 751,584 for 3,704, against
  ~352,000 with the code in RAM-H.
- The bench now counts the FRT at the clock / 128 (wraps at 8.4 M cycles) and shows OVER for an interval near the
  wrap. All text sits 3 columns and 2 rows in from the edges, with the disc's letter on every line: the owner's
  television hides the first row and column.

## 2. The console's memory in Ymir

Ymir charged a cache miss with the region's access time, but an instruction fetch nothing at all. Two changes:
- **`tools/ymir/ymir_fetch.patch`** (on Ymir `166a7fd`): an instruction fetch that misses the cache (or reads
  through it) costs the region's access time, as a data read does.
- **`YMIR_T`** in `ymir_run` and `xcheck_ymir` (`sh2ymir.h`): each region's access times,
  `start-end:read:write,...`.

The model, from the timing disc's own memory test against the console's (V4):

```
YMIR_T="6000000-7ffffff:9:1,200000-3fffff:59:1,2000000-4ffffff:106:1"
```

With it, the disc's memory test in Ymir gives the console's figures (RAM-H miss 13.0, RAM-L 63.0, cart 110.0 cycles a
turn). `tools/ymir/bench_run.sh` runs a timing disc this way and prints its screen.

**Against the console:**
- disc A: 5-6 % high (1,203,072 / 1,357,184 against 1,148,832 / 1,274,752);
- disc E: 11-14 % high in all 12 windows, and it confirms the wrap above.

Close enough to choose between placements without a disc each time. The console still decides.

## 3. What the model says

The busiest window (29,552), the busiest frame:

| | cycles |
|---|---|
| A (hot code in RAM-H, the rest in RAM-L) | 1,203,072 |
| **F: all code in RAM-H** (Jo Engine's unused 384 KB malloc pool cut to 64 KB) | **1,089,792** |
| G: F compiled with `-Os` (9 % smaller) | 1,163,648 |
| H: F + the V33's RAM (0xD0000-0xFFFFF) in RAM-L through the window | 1,155,584 |
| F with the cart as fast as RAM-H | 857,216 |
| F with every miss as cheap as Ymir's default | 529,408 |

These include the checker's count (~15 %). In F, the 1.09 M splits into about:
- **530 k** the instructions themselves;
- **330 k** cache misses in RAM-H (the code: 160 KB of it runs in these four frames, 56 KB holds 90 % of the
  instructions, against a 4 KB cache);
- **230 k** the V33's memory in the cart.

## 4. Where the instructions go

The simulator with line numbers (`SH_CFLAGS=-g`), window 29,552: 13.3 SH-2 instructions per V33 instruction (docs/02
estimated 6-8).

| | share |
|---|---|
| the instructions' own code | 44 % |
| memory reads and writes (`rt.h` `rw`, `ww`, `wb`) | 20 % |
| interrupt points (function starts, loop heads) | 10 % |
| the count (bench only) | 8 % |
| calls, returns, resume checks | 9 % |

The 25 busiest functions take 68 % of the time; the sprite list builder (F_34285) alone 13 %.

## 5. Where this leaves the project

As translated now, the busiest frames need about 2.4 frames of the master SH-2 on the console, the count taken off.
Placement alone gives about 10 %. The work that follows:
1. The interrupt check and the count as one flag; no resume test at every function's start.
2. The hottest functions written by hand for the SH-2, each checked against MAME as the translation is: the sprite
   list builder first (its output is what the picture will draw anyway).
3. Then the picture (step 3), on the slave SH-2.

No new disc until a build is worth timing.
