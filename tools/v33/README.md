# tools/v33 - R-Type Leo's V33 program on the PC and on the SH-2

| file | what |
|---|---|
| `mame/` | MAME 0.264's nec core (BSD-3-Clause, Bryan McPhail), unchanged |
| `v33.h`, `v33.cpp` | that core in a class of its own (the reference) |
| `lock.cpp` | the core alone against a MAME capture, instruction for instruction |
| `pcs.py` | the instruction addresses and how each was reached, from capture traces |
| `xlat.py` | the translator: each instruction to C with MAME's semantics; `--blocks` cuts them into blocks |
| `rt.h`, `v33state.h` | the state and helpers the translated C uses (PC or `V33_SAT`) |
| `xcheck.cpp` | the translated C against a MAME capture; `BLOCKS=1` the blocks; `SH=<dir>` the blocks as the SH-2 build, on `sh2sim.h`; `POLICY=1` the blocks with interrupts as the Saturn takes them; `FUNC=1` the functions (`IDLE=1` skips the wait loop; `SHF=<dir>` as the SH-2 build, `SHLOG=` its instructions per interrupt, `SHPROF=` per function); `DISPLOG=` the dispatches |
| `rt_run.c` | the dispatcher, the interrupt entry, the nested dispatcher (functions, docs/04) |
| `sh2sim.h` | a small SH-2 interpreter (counts instructions exactly) |
| `sh_build.sh`, `sh_glue.c`, `sh_stubs.s` | the SH-2 build for `xcheck SH=1`; `FUNC=1` for `SHF=1` (`COUNT2=1`: the count's own cost) |
| `sh2ymir.h`, `ymir_build.sh` | the SH-2 build on Ymir's SH-2, in cycles (`xcheck_ymir`; `YMIR_SLOW=1` Ymir's slower timings, `YMIR_NOCACHE=1`) |
| `covpcs.py` | the whole game's instructions from `tools/m1/coverage.lua`'s trace (a fifo) |
| `reach.py` | what a recursive descent through the ROM can reach (an upper bound) |
| `shcost.py` | the SH-2 instructions a frame, from `xcheck`'s block counts |

The generated C comes from the game's ROM: it is never committed. Captures: `tools/m1/capture.lua`. The steps: docs/03, docs/04.

The functions' build: `python3 xlat.py <roms> gen.c <traces> --blocks --idle 3000:078c --ss e000`, then
`gcc -O2 -DV33_ICOUNT -c gen.c rt_run.c` with `xcheck.cpp v33.cpp`, or `FUNC=1 sh sh_build.sh gen.c <dir>`.
