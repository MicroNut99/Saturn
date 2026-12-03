# R-Type Leo Saturn

Irem's R-Type Leo (1992, the M92 arcade board) on the Sega Saturn, as software. The game's V33 program is translated to
SH-2 code, its picture is drawn by VDP1 and VDP2, the music plays as CD audio and the effects as PCM. It is for the
owner's Saturn with a Fenrir and the 4 MB RAM cart. Ymir is the emulator.

No game data is in this repository: you need your own R-Type Leo (World) ROM set.

| round | what |
|---|---|
| [docs/01](docs/01_PLAN.md), 3 Dec 2026 | the plan: the arcade against the Saturn, the way, the steps |
| [docs/02](docs/02_STEP1_MEASURED.md), 3 Dec 2026 | step 1 measured in MAME through the whole game: the CPU busy 32-48 % of a frame on average (105 % at worst), up to ~27,000 instructions a frame; up to 1,651 bg tiles and 531 sprite tiles on screen; an area's graphics at most ~1 MB; one raster split (the status bar) plus three parallax bands in area 2. The Saturn can keep up; step 2 measures the translated code's cost |
