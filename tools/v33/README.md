# tools/v33 - R-Type Leo's V33 program on the PC and on the SH-2

| file | what |
|---|---|
| `mame/` | MAME 0.264's nec core (BSD-3-Clause, Bryan McPhail), unchanged |
| `v33.h`, `v33.cpp` | that core in a class of its own (the reference) |
| `lock.cpp` | the core alone against a MAME capture, instruction for instruction |
| `pcs.py` | the instruction addresses and how each was reached, from capture traces |
| `xlat.py` | the translator: each instruction to C with MAME's semantics; `--blocks` cuts them into blocks |
| `rt.h`, `v33state.h` | the state and helpers the translated C uses (PC or `V33_SAT`) |
| `xcheck.cpp` | the translated C against a MAME capture; `BLOCKS=1` the blocks; `SH=<dir>` the blocks as the SH-2 build, on `sh2sim.h` |
| `sh2sim.h` | a small SH-2 interpreter (counts instructions exactly) |
| `sh_build.sh`, `sh_glue.c`, `sh_stubs.s` | the SH-2 build for `xcheck SH=1` |
| `shcost.py` | the SH-2 instructions a frame, from `xcheck`'s block counts |

The generated C comes from the game's ROM: it is never committed. Captures: `tools/m1/capture.lua`. The steps: docs/03.
