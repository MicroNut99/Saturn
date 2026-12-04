# 07 - the first Saturn build: a timing disc for the console (3 Dec 2026)

docs/06 measured the translated code in Ymir. Ymir cannot say where code and data should sit (docs/06 section 5),
and the real SH-2's cycles only come from the console. This round builds a disc that boots on the Saturn, runs the
translated code over the test windows, and shows the busiest frame of each in cycles.

## 1. The disc

`tools/bench/`, on **Jo Engine** (the owner's copy, `S:\!\Saturn\joengine-master`):
- its Linux toolchain (gcc 8.2, `sh-none-elf`);
- its makefile, its IP.BIN, its CD reading and its text output.

What it does:
- **The windows:** xcheck writes each of the 13 test windows (`EXPORT=<file>`, with `FUNC=1 IDLE=1`) as one file: the
  V33's registers, its 1 MB of memory, the I/O log, the interrupt schedule and the registers at the end. These are game
  data: they go on the disc, never into the repository.
- **The code:** the translated functions (`xlat.py --funcs-only`) and `rt_run.c`, compiled apart without LTO.
  - 213 hot functions (95.6 % of the cycles the simulator measured in the busy windows, 400 KB) stay in RAM-H.
  - The other 317 go to the low work RAM (`place.py`: Jo Engine's `JO_LOW_WORK_RAM` section, copied there at boot).
  - The whole 812 KB does not fit in RAM-H beside Jo Engine.
- **The V33's memory:** in the 4 MB RAM cart, at 0x026F0000. It is copied there from the file, the caches are purged,
  then the code runs. The cart is enabled by hand; Jo Engine's RAM-cart module would hand the cart out to its
  `jo_malloc`.
- **The replay** (`bench_glue.c`): the same I/O log, interrupt schedule and wait-loop skip as the PC checker.
  - The master SH-2's free-running timer (the clock / 32) is read at each interrupt.
  - The interrupts are off while a window runs.
- **The screen:** for each window, the busiest and the mean frame in cycles, and OK when the registers at the end
  equal the PC checker's (and so MAME's).

`tools/ymir/ymir_run.cpp` (+ `build.sh`) boots a disc in Ymir without a window:
- the owner's US BIOS 1.01a;
- the BIOS settings pre-set, so it does not stop at its language screen;
- `--cart` puts the 4 MB cart in the slot.

It writes the last picture and can dump memory.

## 2. In Ymir

```
R-TYPE LEO SATURN - TIMING V1
W29552.BIN  555776  540416 OK
W37400.BIN  547136  523744 OK
W61680.BIN  515648  475968 OK
W49592.BIN  503840  429888 OK
W6029.BIN   447104  420256 OK
W43135.BIN  425120  351200 OK
W53648.BIN  222432  218688 OK
W24315.BIN  212128  202432 OK
W33362.BIN  212064  208928 OK
W16264.BIN  212704  109280 OK
W3704.BIN   136224  128480 OK
W15957.BIN  134784   37248 OK
```

All 12 OK: the build runs the translated code correctly on Ymir's Saturn. These cycles include the PC checker's count
(about 15 %, docs/04), which the game build will not have.

**A frame:**
- In the 320-pixel modes (the game's 320 x 240), the SH-2 runs at 26.85 MHz: **about 447,000 cycles a frame**.
- In the 352-pixel modes it runs at 28.64 MHz: 477,000, the figure docs/04-06 used.

## 3. The kit

The kit is `S:\!\Saturn\work_claude\timing_v1\`: `game.cue` and `game.bin` (md5 `38a7887b...`), and `README.txt`.
- Boot it from the Fenrir with the 4 MB cart in the slot.
- A photo of the finished screen is the console's measurement.

## 4. Next

1. The console's numbers (the owner's photo), against Ymir's above. They settle how much faster the code has to get,
   and whether RAM-H against the low work RAM against the cart matters (a V2 can move things).
2. Meanwhile: fewer instructions (docs/04 section 5), and step 3, the picture.
