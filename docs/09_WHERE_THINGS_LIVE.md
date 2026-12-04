# 09 - what memory costs on the console, and timing build V5 (3 Dec 2026)

## 1. V4 on the console (the owner's photo, 3 Dec 22:36)

V4 timed one memory access in three places. Each figure is cycles per loop turn: 4,096 turns, the FRT at the clock / 8,
interrupts off, and an empty turn costing 3.01.

| | read, a cache miss (16-byte steps over 64 KB) | read, a cache hit | 16-bit write |
|---|---|---|---|
| RAM-H (work RAM, high) | 13.10 | 9.13 | 9.02 |
| RAM-L (work RAM, low) | 62.84 | 9.90 | 9.21 |
| the 4 MB RAM cart | **110.08** | 10.67 | 9.15 |

Take off the empty turn and the loop's own work (Ymir, with 2-cycle memory: 6.0 / 8.0 / 10.0). What the memory adds:
- a cache line read from RAM-H costs about 10 cycles;
- a line from RAM-L costs about 60;
- a line from the cart costs **about 107**.

Hits and writes cost about the same everywhere. Ymir gives every region 2 cycles, which is why the console needs
2.5-3.4 times Ymir's cycles (docs/08 section 6).

The same disc's windows: worst 1,382,528 cycles (37,400), the first 1,195,904. These are a little under the earlier
photo (V2/V3).

The cost on the console:
- the V33's memory in the cart (every miss about 107 cycles);
- the code that runs from RAM-L (about 60).

## 2. Timing build V5: five discs (`work_claude\timing_v5\A`-`E`)

RAM-H holds Jo Engine, the hot code and now part of the V33's memory. It is 1 MB, so each disc trades code for data.
The code stored for the low work RAM also sits in RAM-H until it is copied.

| disc | the V33's memory in RAM-H (`rt.h V33_EPAGE`, `V33_HWLO`/`V33_HWSIZE`) | code in RAM-H (share of the cycles, sim) |
|---|---|---|
| A | none (all in the cart) | 400 KB, 251 functions (97 %) |
| B | page E, 64 KB (the work RAM: SS) | 300 KB, 168 functions (93 %) |
| C | 0xD0000-0xEFFFF, 128 KB (VRAM and work RAM) | 240 KB, 131 functions (89 %) |
| D | 0xD0000-0xFFFFF, 192 KB (with the sprite, palette and register page) | 200 KB, 105 functions (86 %) |
| E | none | none (all in RAM-L) |

- `rt.h`'s window takes any base and size now: an access inside it goes to an array in RAM-H.
- The window's SS-relative accesses still need no test (gcc folds it).
- `bench_glue.c` holds the array; `main.c` copies the window from the file.

All five run all 12 windows OK in Ymir. The five photos say:
- whether the V33's RAM or the code belongs in RAM-H;
- how much a miss in RAM-L costs a whole frame (E against A).
