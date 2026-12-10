# 61 - How Jo Engine boots R-Type Leo (10 Dec 2026)

Written for another AI (the owner: "Explain to another AI how you used Jo to boot RType"). Everything here is V42's
source: `tools/game/sat/build.sh`, `makefile`, `conv.sh`, `main.c`, `glue.c`.

Jo Engine (johannes-fetz/joengine, the owner's `joengine-master`) is used for three things: **the build, the disc, and
the first seconds after power-on.** After the load the game drives the hardware itself; Jo's frame loop, its sprite
system and its modules are not used.

## 1. The build

- `tools/game/sat/makefile` is an ordinary Jo Engine makefile: it includes `$(COMPILER_DIR)/COMMON/jo_engine_makefile`.
  - Every Jo module is off except `JO_COMPILE_WITH_DUAL_CPU_MODULE`.
  - `JO_VDP1_MAX_COMMANDS = 64` (small: the slave writes VDP1's command list itself).
  - `JO_GAME_TITLE = RTYPE LEO SATURN`, `JO_GAME_VERSION = V0.001` - SAROO matches games by these
    (`[#R-Type_Leo_SegaSaturn_v30] [ V0.001]`).
- The C parts (`main.c glue.c m92m.c satconv.c snd.c save.c menu.c pgs.c`) are built by Jo's own compiler,
  `sh-none-elf-gcc 8.2.0`.
- The game itself is the arcade's V33 program translated to SH-2 assembly by `tools/v33/shgen.py --paged --hot`
  (docs/12, 35), assembled into `gen_sat.o` and linked in by `LIBS := gen_sat.o $(LIBS)`. `nec_c.py` adds MAME's V33
  core in C as the fallback for code the translation does not cover.
- `build.sh` runs make with `LDFILE=<edited copy of Jo's jo.linker>`, `CONV="sh conv.sh"`,
  `JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC=36864` (`HEAP`), and `JO_CD_AUDIO_DIR=<tracks>` when test tones are wanted in Ymir.
- **The link script** (a `sed` in `build.sh` over Jo's `jo.linker`):
  - adds `.cold 0x02400000 : { *(.pg.code) *(.pg.far) }` - the translated functions outside the core, at the 4 MB
    cart's addresses;
  - sets `_pg_cache_lo` / `_pg_cache_hi` from the program's end up to 0x060F8000 - the cache in RAM-H;
  - moves Jo's stack from 0x060FBC00 to 0x060FDC00.
- **`conv.sh` takes the place of Jo's objcopy step.** It writes the program without `.cold`, writes `.cold` on its own
  as `cd/COLD.BIN` (and `COLD2.BIN`), adds each piece's sum (`pgsum.py`) and the memory sums file `SUMS.BIN`
  (`sums.py`), and stops the build if the cart's code would reach G.BIN (`GM_G_AT`).
- The whole command: docs/56 section 3.

## 2. The disc

- Jo's makefile makes it as usual: its `IP.BIN` (`ip.S`) loads the first file, `cd/0.bin` (the program), to
  **0x06004000** and jumps there.
- Beside it in `cd/` (game data - never committed): `PRG.BIN` (the arcade program's image), `COLD.BIN`, `COLD2.BIN`,
  `G.BIN`, `G2.BIN`, `G4.BIN` (graphics), `SND.BIN` (the effects), `LOAD.BIN` (the loading picture), `SUMS.BIN`.
- The music is CD audio. `tools/snd/make_disc.sh` builds Jo's `JoEngineIsoToBin.c` and joins `game.iso` with
  `Track02.wav`-`Track11.wav` into `game.bin` + `game.cue`, in Jo's layout (2 s after the data track, 2 s before the
  first song). It runs on the owner's PC, where the tracks are.

## 3. Power-on to the game: `jo_main()` (`main.c`), in order

1. `jo_core_init(JO_COLOR_Black)` - Jo's VDP, interrupt and CD set-up.
2. A pattern written into the stack, so its lowest point can be measured later.
3. **The cart:**
   - `*(u16 *)0x257EFFFE = 1` - the 4 MB RAM cart on;
   - a dummy read of `0x22400000` (SCU precaution);
   - **SAROO:** if the BIOS's backup pointer at `0x06000358` is `0x02xxxxxx` (SAROO's own program) **and**
     `0x25807000` reads `0x5253` ("SR"), it is a SAROO, and the A-bus timing write (`ASR0 = 0x23301FF0` at
     `0x25FE00B0`) is left out. On every other console it is written (docs/57);
   - the refresh register `0x25FE00B8 = 0x13`.
4. **The loading screen:** `LOAD.BIN` on Jo's NBG1 bitmap (`jo_vdp2_set_nbg1_image`), `jo_printf(2, 2, "Loading...")`.
5. **The files, with `jo_fs_read_file_ptr` (Jo's CD block DMA path):**
   - `SND.BIN` into the sound processor (`gm_snd_init`), then the sound clock checked;
   - `PRG.BIN` into the V33's memory (low work RAM, through the cache-through addresses), its reset bytes moved to
     0xFFFF0;
   - `G4.BIN` and `G2.BIN` into the same area for the moment;
   - `COLD.BIN` **straight into the cart at 0x02400000**, `G.BIN` into the cart at `GM_G_AT` (its header must read
     "RTG2").
6. The memory checked against `SUMS.BIN` (**MEMORY RIGHT** / **MEMORY BAD** on the screen); the save set up
   (`gm_save_init`).
7. `jo_core_tv_off()`; the graphics copied from the temporary area into VDP2 VRAM and the area cleared; `vdp_init()`
   writes every VDP2 register itself (320 x 240, the VRAM cycle patterns from Sega's manual, four planes, line tables,
   windows) - Jo's VDP2 settings are replaced.
8. The game's exception and interrupt handlers through Jo's `__jo_core_set_interrupt_handler`: vectors 4, 6, 9, 10,
   11 (NMI), 0x40 / 0x41 (V-blank in / out), 0x43 (timer 0). The slave sets its own exception handlers.
9. `gm_menu_init()`.
10. `jo_core_exec_on_slave(slave_main)` - the **slave SH-2** from now on turns the arcade's picture into VDP1 sprites
    and VDP2 planes, every frame.
11. `gm_run()` (`glue.c`; it never returns) - the **master SH-2** resets the board's model, starts the code cache
    (`pg_init(pg_cache_lo, pg_cache_hi)`), sets the V33's registers to their reset (PS FFFF, IP 0) and runs the
    translated game (`v33_run`).

## 4. How the code runs once the game plays

- About 296 core functions stay in RAM-H. Each of the other ~1,950 is a piece of `COLD.BIN` in the cart; when one is
  called, `pg.c` copies it into the RAM-H cache, checks its sum and runs it there. **No code ever runs from the cart.**
  A piece with a bad sum is read again from the CD.
- Cart reads and CD commands are never done at the same time (the A-bus lock, `pgs.c`).

## 5. What to keep (each learned on the console)

- **Load the cart with Jo's DMA file read** (`jo_fs_read_file_ptr` into 0x02400000). V31-V33 copied disc -> work RAM
  -> cart by the CPU and all three failed on the console (docs/52).
- **No code in the cart.** On the owner's cart single bits changed while code ran from it (docs/33, 34); it is a
  checked store only.
- **On SAROO, ASR0 is not written.** SAROO keeps its own A-bus timing (0x38803880); Sega's value broke its cart and
  its save (docs/51, 57). A pull request to SAROO is up so it takes Sega's timing too.
- **The cart's ID cannot tell a SAROO** (it always answers 4 MB) - hence the backup pointer and the "SR" register.
- **The 21-pin Fenrir's DirectBoot never hands over to the disc**: a 612-byte program that only turns the screen blue
  never ran there (docs/54). Not fixable from the game; launching through the BIOS (C or Z) works.
- Ymir for every emulator run; a clean Ymir run is never a console pass. The console decides.

The same text, for any Saturn game, is in MicroNut99/Saturn_BootCamp's `docs/02_BOOTING_A_GAME_WITH_JO_ENGINE.md`.
