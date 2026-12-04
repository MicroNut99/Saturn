# R-Type Leo Saturn

Irem's R-Type Leo (1992, the M92 arcade board) on the Sega Saturn, as software. The game's V33 program is translated to
SH-2 code, its picture is drawn by VDP1 and VDP2, the music plays as CD audio and the effects as PCM. It is for the
owner's Saturn with a Fenrir and the 4 MB RAM cart. Ymir is the emulator.

No game data is in this repository: you need your own R-Type Leo (World) ROM set.

| round | what |
|---|---|
| [docs/01](docs/01_PLAN.md), 3 Dec 2026 | the plan: the arcade against the Saturn, the way, the steps |
| [docs/02](docs/02_STEP1_MEASURED.md), 3 Dec 2026 | step 1 measured in MAME through the whole game: the CPU busy 32-48 % of a frame on average (105 % at worst), up to ~27,000 instructions a frame; up to 1,651 bg tiles and 531 sprite tiles on screen; an area's graphics at most ~1 MB; one raster split (the status bar) plus three parallax bands in area 2. The Saturn can keep up; step 2 measures the translated code's cost |
| [docs/03](docs/03_STEP2_TRANSLATOR.md), 3 Dec 2026 | step 2 begun: MAME's V33 core on its own; the translator (V33 to C, MAME's semantics); 13 windows from all six areas, 1.48 M instructions, equal to MAME instruction for instruction, as single instructions, as blocks and as the SH-2 build (sh2sim). Cost: 16 SH-2 instructions per V33 instruction in the blocks, 22 with dispatch: 595 k a frame at worst against ~477 k. Next: each subroutine as one C function |
| [docs/04](docs/04_STEP2_FUNCTIONS.md), 3 Dec 2026 | step 2 continued: each V33 subroutine as one C function (calls as C calls, checked on return; a nested dispatcher for returns elsewhere); the registers in the global struct, IP and flags in a local copy; SS a constant; equal to the blocks and to MAME in all 13 windows, on the PC and as the SH-2 build. Then interrupt checks only at function starts and loop heads, 32-bit registers, flags stored only where they can be read. The worst frame 595 k SH-2 instructions -> 345 k (against ~477 k cycles). Next: smaller code, then cycles in Ymir (needs a BIOS) |
| [docs/05](docs/05_STEP2_WHOLE_GAME.md), 3 Dec 2026 | step 2: the whole game's code. A sampled trace of the full run finds 24,724 instructions (the 13 windows had 8,529); all translate, the windows stay equal to MAME. The SH-2 code is 3.46 MB (does not fit the 1 MB RAM-H); the worst frame 369 k instructions. Next: less code (shared blocks once), hot code in RAM-H, a fallback for untranslated code, cycles in Ymir (needs a BIOS) |
| [docs/06](docs/06_STEP2_CYCLES_IN_YMIR.md), 3 Dec 2026 | step 2: the SH-2 build run on Ymir's SH-2 (its core library, `sh2ymir.h`, `ymir_build.sh`), caches on, the V33's memory in the 4 MB cart: equal to the PC in all 13 windows. The worst frame 460 k cycles with Ymir's default timings, 701 k with its slower ones, against ~477 k a frame: about 1.5x faster still needed. Page E in RAM-H tried (`V33_EPAGE`): slower in Ymir, whose timings do not tell RAM-H from the cart - for the console. Next: shared code once, the console with the FRT |
