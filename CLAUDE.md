# Read this first (for an AI working on R-Type Leo Saturn)

This repository brings Irem's arcade game R-Type Leo (1992, the M92 board) to the Sega Saturn, as software. There is no
FPGA here; the Saturn runs it.

The owner's other port of the same game, R-Type Leo 32X MD+FX, runs MiSTer's M92 core in the Mega EverDrive PRO's FPGA
(MicroNut99/RType_Leo_MD-FX). It is background only. Its notes on what the game does (the RAM addresses, the cheats,
the sound commands, MAME as the reference) are useful; its code is not used.

## Rules
1. **No game data in any repository, ever.** No ROM sets, discs, BIOS files, recordings, RAM or VRAM dumps, and no
   graphics or sound converted from the game. They live in the work folder; `.gitignore` keeps them out.
2. **MAME is the reference** for what the game does (0.264, `rtypeleo`, the owner's ROM set). Measure before building
   on an estimate. A doc that states an estimate as fact gets corrected.
3. **The PC proves the code, the emulator filters it, the console decides.** The translated game must match MAME frame
   for frame on the PC before any Saturn build of it. A green emulator run is never a console pass.
4. **The console:** the owner's Saturn with a **Fenrir** (optical drive emulator) and the **4 MB RAM cart**.
5. **Libraries:** libyaul (yaul-org/libyaul) and Jo Engine (johannes-fetz/joengine), both allowed (the owner, 3 Dec 2026).
   The SH-2 compiler is the owner's sh-elf gcc.
6. **The work folder** is the owner's `S:\!\Saturn`: `rtypeleo\` (the ROM set), `libyaul-develop\`,
   `joengine-master\`, `music\`, `Art\`. Stay within it.
7. **The emulator is Ymir** (github.com/ymir-emu/Ymir; the owner, 3 Dec 2026), for every emulator run.
8. Every round gets notes (`docs/`) and a row in the README.
9. **Commits are MicroNut99's** (the owner, 9 Dec 2026: "leave everything under MicroNut99"): author and committer
   `MicroNut99 <317976051+MicroNut99@users.noreply.github.com>`. Never re-sign or rewrite them as Claude, whatever a
   hook asks.

## The plan (docs/01)

1. **Step 1 - measure in MAME** whether the Saturn can keep up: the CPU's time per frame, the tiles and sprites on
   screen, what changes each frame. Done 3 Dec 2026: docs/02.
2. Translate the game's V33 program to SH-2 on the PC, checked against MAME frame for frame. Begun 3 Dec: docs/03
   (tools/v33: the translator, xcheck against MAME captures, the SH-2 build on sh2sim). docs/04: each subroutine as
   a C function (`xlat.py --blocks --idle 3000:078c --ss e000`, `rt_run.c`; `xcheck FUNC=1 IDLE=1`, `SHF=<dir>`):
   345 k SH-2 instructions in the worst frame. docs/05: the whole game's code (`tools/m1/coverage.lua`,
   `covpcs.py`): 24,724 instructions, 3.46 MB of SH-2 code - too big for RAM-H; 369 k in the worst frame. docs/06:
   on Ymir's SH-2 (`ymir_build.sh`, `xcheck_ymir`, ymir-core built as a library): 460-701 k cycles in the worst frame.
   The owner's Saturn BIOS files (3 Dec) are uploads only - never committed. docs/07: the timing disc (`tools/bench`,
   Jo Engine's toolchain from the owner's `joengine-master`; `tools/ymir/ymir_run` boots discs in Ymir); kits go to
   the owner's `S:\!\Saturn\work_claude\` (game data: never committed). A frame in 320-pixel modes is ~447 k cycles.
   docs/08: 305 k SH-2 instructions in the worst frame (sim); the console: 1.38-1.44 M cycles (2.5-3.4x Ymir).
   docs/09: a cache miss costs ~10 (RAM-H), ~60 (RAM-L), ~107 (cart) cycles; timing build V5 (five placements).
   docs/10: V5's results; a console model in Ymir (`tools/ymir/ymir_fetch.patch`, `YMIR_T`, `bench_run.sh`) within
   5-14 % of the console - use it instead of a disc for each placement. All code in RAM-H: 1.09 M cycles at worst.
   docs/11: hand-written functions (`tools/v33/nat/`, `xlat.py --native`; the translation `<name>_x` takes over at
   interrupt points and jumps out); byte registers, no write test. 1.05 M cycles at worst in the model.
   docs/12: our own code generator (`tools/v33/shgen.py`, `shgen_build.sh`, `shgen_rt.s`; bench `build.sh <jo> <dir>`):
   every function as SH-2 assembly, checked with `xcheck SHF=<dir>` in all 12 windows; `--exit-dead`; page E in RAM-H
   (`V33_EPAGE`). 591 k cycles at worst in the model, count included.
   docs/13: the game build (`SHGEN_GAME=1`, bench `EXTRA=-DBENCH_GAME`; `rtwork/sat/gm.sh`): 10 of 12 windows within
   a frame in the model, the two busiest 507-509 k (~13 % over).
3. The picture on the PC, drawn the Saturn's way (VDP2 planes, VDP1 sprites), equal to MAME. Begun 4 Dec: docs/14
   (`tools/pic`: `capture.lua` in MAME -> `m92ref.cpp` re-makes MAME's picture, 0 pixels off in 12 windows; the
   ROMs extracted to the work folder; `M92_STATS=1` what the game uses; the plan for NBG0-3 and VDP1).
   docs/15: `satconv.c` (M92 state -> VDP1 / VDP2 data) + a VDP model in `m92ref M92_SAT=1`: 0 pixels off in all 12
   windows. Build: `gcc -c satconv.c; g++ m92ref.cpp satconv.o`.
   docs/16: the replay disc `tools/pictest` (`pack.py` -> G.BIN / W*.BIN, kit only; `build.sh`, `picrun.sh`,
   `piccmp.py`): in Ymir 0 pixels off in all 12 windows. Next: the game build (V33 on the master, the picture on the slave).
4. The first Saturn build: Ymir, then the console. docs/17: the game build on the PC from the reset (`tools/game`:
   `gamelog.lua` + `snaphash` log MAME's whole run, `ghost.cpp` checks the translation against it on `m92m.c`;
   `COVOUT=` adds code the coverage missed; `nec_c.py` = MAME's core in C). docs/18: game build V1
   (`tools/game/sat/build.sh <jo> <roms> <prefix> <data> <hot list>`, `pack_game.py` for PRG.BIN / G.BIN; `HEAP=8192`):
   in Ymir boot, title, attract demo. Kit `work_claude\game_v1`. docs/19: game V2, the picture every frame (satconv
   converts only what changed: rows by checksum, `src[]`, 41 columns): 6,908 pictures of 7,144 frames in the console
   model. Kit `work_claude\game_v2`. Next: the console.
5. The sound (CD audio music, PCM effects on the SCSP), the menu, the save. docs/20: game V3, the sound (`snd.c`; the
   effects `tools/snd/rec.sh` + `pack_snd.py` -> SND.BIN; the disc with the songs `tools/snd/make_disc.sh`, run on the
   owner's PC). Kit `work_claude\game_v3`. docs/21: game V4, the menu and the save (`menu.c`, `save.c`; ymir_run's
   `YMIR_PAD`, `YMIR_SHOT`, `YMIR_BUP`). Kit `work_claude\game_v4`. RAM-H and the cart's cold area are full (docs/21).

## Pick up here (9 Dec 2026, 19:40) - FINAL

- **V42 is the final build (the owner, 19:31: "V.30 isnt the final build anymore. V.42 is"; docs/60).** The source is
  V42's. The README's "final build" section lists what V42 adds to V30 and what runs it.

## Pick up here (9 Dec 2026, 15:30)

- docs/59 section 3: **V42** (kit `work_claude\game_v42`) = V41 + the SAROO credit's four names (+ TrekkiesUnite118).

## Pick up here (9 Dec 2026, 13:20)

- docs/59: **V41** (kit `work_claude\game_v41`) = V40 + the music player stops the drive and asks for the track 8
  blanks later, rechecking after 1.5 s (the owner: wrong / no tracks on the console; right in Ymir with test tones -
  `TRACKS=/home/claude/rtwork/tones`, `YMIR_WAV`); CREDITS: THE SH-2 BY FABLE, no MUSIC / FX line. Not on the console.

## Pick up here (9 Dec 2026, 12:30)

- docs/58: **V40** (kit `work_claude\game_v40`) = V39 + the name entry (A / B / C a letter, START walks to END; the
  entry's record is found by its bytes, never by a MAME address - object slots move) + CREDITS: the SAROO credit in
  place of the run's figures. `ymir_run` has `YMIR_POKE` / `YMIR_WATCH` (build: this Ymir checkout needs `-flto
  -fuse-ld=lld` and no `override` on `InstructionCycles`). A table score in Ymir: E2259-E225B = score / 10 in BCD,
  E229A = lives. Not on the console yet.

## Pick up here (9 Dec 2026, 09:40)

- docs/57 section 3: **V39** (kit `work_claude\game_v39`) = V38 with SAROO's ID read only when 0x06000358 is 0x02xxxxxx
  (V34's guard): other consoles start exactly as V30. V38 replaced, never run. The owner (10:02): V39 on the 21-pin
  Fenrir still needs C - expected (DirectBoot is the Fenrir's, docs/54).

## Pick up here (9 Dec 2026, 09:20)

- docs/57: **V38** (kit `work_claude\game_v38`) = V37 + on SAROO the ASR0 write (0x23301FF0) left out (`main.c`,
  `gm_saroo`: 0x25807000 = 0x5253). A SAROO user's V30 fix (`M_605DB42=0009`) NOPs exactly that store. Not run on SAROO
  yet; V37 / V38 not on the console yet.

## Pick up here (8 Dec 2026, 23:30)

- docs/56: **V37** (kit `work_claude\game_v37`) = V30 + CREDIT LIMIT (options: FREE / 1-9). **The build workspace is
  rebuilt** (`rtwork`, backed up to `work_claude\rtwork_backup\rtwork_v37.tgz` - unpack into `/home/claude` first in a
  new container): coverage `rtwork/cov/v30f`, `rtwork/sat/open.txt` (315), core `rtwork/sat/core_v30_296.txt`, pack
  `rtwork/gamecd10`, HEAP 36864; the build command in docs/56 section 3. Same blocks / functions / resume list as V30,
  not byte for byte. **Not on the console yet.** Next (the owner, when he has the machine): SAROO's boot, V33's timing
  fix into this source (docs/51) - not V31-V33's CPU cart load.

## Pick up here (8 Dec 2026, 17:30) - FINAL then, superseded by V42 (docs/60)

- **V30 is the final build (the owner, docs/55).** The source is V30's (`7b7099d`); V31-V36 withdrawn, `tools/patch`
  removed. The README's "final build" table: Fenrir 20-pin works, 21-pin with Z or C (not A), CD-R reported, SAROO not
  working (the owner's README edit; he will build a Saturn for it).

## Pick up here (8 Dec 2026, 17:15)

- docs/54: **V36** (kit `work_claude\game_v36`) = V35 with a 612-byte first file (`tools/patch/boot0`: blue screen,
  then reads `MAIN.BIN` = the program into 0x06004000). On the Fenrir's DirectBoot: blue = our code runs.
  **The owner's video (17:20): no blue - the 21-pin Fenrir never hands over; our code never runs there. The same disc
  starts with A on the 20-pin Fenrir: the cause is that console's setup (Fenrir firmware, the Pseudo Saturn Kai cart).**

## Pick up here (8 Dec 2026, 16:45)

- **The owner has no SAROO** - do not talk about it unless there are changes to show.
- docs/53: the 21-pin Fenrir's DirectBoot hangs at its LOADING before our program runs (V34 unchanged). V35 (kit
  `work_claude\game_v35`) = V34 + product number `T-RTLEO01` in the header (a guess). Launch choice C / B works.

## Pick up here (8 Dec 2026, 16:20)

- docs/52: **V31, V32, V33 are broken on the console (the CPU's cart load); V30's load is the one that works.** V34 (kit
  `work_claude\game_v34`) = V30's disc patched (`tools/patch/v34_saroo.py`): SAROO's timing, diags off, version 34.
  **The build workspace (`rtwork`: coverage game2k, pack gamecd10, core list, kits) is gone with the old container** -
  a source build needs it remade first. The 21-pin Fenrir: its DirectBoot hangs at LOADING; through the BIOS V30 runs.

## Pick up here (8 Dec 2026, 05:10)

- docs/51: **V33** (kit `work_claude\game_v33`): on SAROO the A-bus timing is SAROO's own (0x38803880) - found by
  0x25807000 = 0x5253; never write 0x23301FF0 there (it broke the cart and SAROO's save code). A failed load says why.

## Pick up here (8 Dec 2026, 12:30)

- **V32** (kit `work_claude\game_v32`, docs/50 section 4): V31 + SCREEN DIAGS off by default (the owner). Keep it off.

- docs/50: **V31** (kit `work_claude\game_v31`): the owner runs it on **SAROO** too (the cart-slot ODE: CD block and
  RAM cart from one FPGA; its Saturn program at 0x02000000 replaces the BIOS's backup library). The cart is loaded
  disc -> work RAM -> cart by the CPU (`main.c cart_load`, `pgs.c gm_cart_repair`), never the CD port straight into the
  cart. Open: whether SAROO's save still crashes (report `AT M S 0006`, `EXC PC 0200xxxx`).

## Pick up here (7 Dec 2026, 17:00)

- **V30 is the owner's final build** (kit `work_claude\game_v30`, docs/49 section 5): V29 + the loading screen's
  `Loading...`, no sound clock line.

## Pick up here (7 Dec 2026, 16:30)

- docs/49: **V29** (kit `work_claude\game_v29`): the owner chose docs/48's option 2 - the master makes the sprites'
  list in its wait loop (`main.c gm_spr_master`, `spr_make`, the lock `spr_lk`, `gm_spr_ready / done`); the slave
  makes it only if the master has not by line 176 (`SPR_LINE`). satconv's hash table in two halves (tiles / sprites).
  SCREEN DIAGS `M`: lists the slave made itself. Watch on the console: G must stay 60 where V28 held it.

## Pick up here (7 Dec 2026, 15:40)

- docs/48: the platforms stretch's PF2 changes are an animated strip (columns 23-25 of every row, a new tile each
  frame) - no memo helps; nothing large left in satconv. Two ways on (the strip at 30 a second when the slave is behind,
  or the sprite list on the master) are the owner's choice. The repository is V28 + sprite commands as longs (no kit).

## Pick up here (7 Dec 2026, 14:30)

- docs/47: **V28** (kit `work_claude\game_v28`): music in the demos (`menu.c`, area byte -> song), OPTIONS' MUSIC PLAYER
  (`snd.c` E0h + n / EFh / FFh), the initials (E3822 60h = the entry, E3899 = letters taken; the third ends it).
- The owner's V27 capture of Inside of Ruins (13-29-50): U halved; the platforms stretch 49-56 pictures a second, the
  layers 170-236 k. The model's profile of it is in docs/47 section 4 - the next work there.

## Pick up here (7 Dec 2026, 13:45)

- docs/46 section 6: **V27** (kit `work_claude\game_v27`): palette by pieces, the block columns, SCREEN DIAGS `N Q V K`.
  V26 on the console: Area 5 P60 but ~0:44-0:59 of 12-10-12 (P45-55, L 181-281). The last boss's bar: intermittent on
  the console only (Ymir draws it right) - not found; the owner is NOT to be asked to reproduce it.
- Profile by cycles and source line: `YMIR_PROF_CYC=1` + `EXTRA=-g` + scratch `bysrc.py` (addr2line).

## Pick up here (7 Dec 2026, 11:00)

- docs/46: **V26** (kit `work_claude\game_v26`). V25 on the console: Area 5 at 55-60 most of the way; two lower
  stretches (L 205-290 k); **the upload overruns the blank on the console (U 44-56 k, Z 35-60)**. SCREEN DIAGS over
  every layer now. `ymir_run YMIR_PROF_CYC=1` profiles by cycles (Ymir checkout change). Open: the last boss's colour
  bar (every second frame on the board, 2 in 36 on the console) - reproduce at the end of a `fullpad` run.
- **Never ask the owner for a test run to get data; work from his captures. Use the game's area names.**

## Pick up here (7 Dec 2026, 00:30)

- **The owner's level: Area 5, INSIDE OF RUINS** (the area byte reads 4) - the stone platforms and blue flames, the
  worm, the octagon room; his captures `2026-12-06_19-45-23.mp4`, `20-07-37.mp4` (V22, ~1:00 the worst), `23-47-40.mp4`
  (V24). **Played, not a demo: never call his play a demo, and work from his captures first.** (The 23:30 note below
  calls the third demo's volcano scene THE INNER CAVES; the owner has since named only Area 5 - do not use that name
  without his word.)
- docs/45: **V25** (kit `work_claude\game_v25`). V24's 30-a-second platforms were the CREDITS page's X - TEST 2 left on
  (X does nothing now). The stop at the area's end: a cart piece wrong after its repair - `PG_DISC` reads it from the
  disc into RAM now. **The cart's contents change during play on his console (CREDITS `CART`)**. SCREEN DIAGS: two
  lines, `X C B O` with `L S U` make the slave's whole second. **Waiting for: Area 5 played with the diags on and the
  menu not opened** - then cut the part that is long (model: NBG1's 92 changed flame entries a picture, docs/45 section 2).
- The container's disk: the owner allowed deleting his uploads older than 6 Dec (done 7 Dec; 4.9 GB free).

## Pick up here (6 Dec 2026, 23:30)

- **Names (the owner, 23:06): the scene of the stall - the attract mode's third demo, storm clouds, a lava floor, a
  rock wall with machinery, the screen shaking - is THE INNER CAVES.** docs/39-42 call it "the volcano" or "area 3's
  demo" (the game's area byte reads 3 there; the area the owner plays as Area 3 is Tropical Forest). Use the game's
  names for areas - the title cards in his captures - not nicknames or the area byte.
- docs/44: **V24** (kit `work_claude\game_v24`; built by Claude Opus 5.5 after the handoff). **Neither V23 nor V24 has
  been on the console.** The ruins: the slave's picture ~243 k -> ~132 k cycles in the model (lazy lines
  `SC_LAZY_LINES` in the makefile, rows picked first, the re-read row one layer's a picture, the master's sprite
  snapshot only the on-screen entries). Measure with `EXTRA="-DSC_LPROF -DLPROF_FROM=15400"` + `pgrun.py 19700`.
  3 lives the default; CREDITS `PIC L / S / U` (the console's own figures - ask for a photograph in the ruins).
- docs/43 (the handoff) still holds for the rest: its open list, how the owner works.

## Pick up here (6 Dec 2026, 22:00) - a handoff: read docs/43 first

- **docs/43 is the handoff**: the last kit V23 (untested by the owner), the repository one step past it and not built
  (`GM_VER` 24: 3 lives the default again, CREDITS `PIC L / S / U`), the open list in order, how the owner works, what
  the container holds and does not keep.
- **The owner's words about a capture come first; say what a fix will not do before he tests it.**
- Next: build V24 and check it; the ruins' speed (docs/43 section 2.1); 5 lives' coverage.
- (21:30, V23:)


- docs/42: **V23** (kit `work_claude\game_v23`, coverage `game2k`). **Not on the console yet.** V22 on the console:
  INVULNERABLE by the game's switch is right (no second ship, the score counts).
  - **The ruins' hitch**: every 64 pixels the game writes the map's strip, every row's count moves. V23: `gm_vblk[]`
    (a count per 8 entries, raised BEFORE the row's - all three writers) and satconv's list of columns (`in->vblk`;
    check `-DSC_BLK_CHECK`, `vbad` 0). Model: those pictures 450-580 k -> 400-440 k: **~1,100 cycles a row before its
    entries are not explained (`-DSC_DBGB`) - the next thing there.** Whether the game itself is slow in the ruins on
    the console is not known (CREDITS in the ruins: SPEED, FB).
  - Defaults: 5 lives, CONTINUE on, AUTOFIRE on. **Open: with 5 lives 93,295 instructions on the core in `late.sh`
    (3 lives: 8,618) - `-DGM_FBLOG`, then a MAME trace with that DIP, coverage `game2l`.**
  - ENTER YOUR NAME (state 5): A / B / C = button 1, up = right, down = left, START = finish (`menu.c`). Not run in
    the emulator.
- (19:15, V22:)


- docs/41: **V22** (kit `work_claude\game_v22`, coverage **`rtwork/sat/game2k`**). **Not on the console yet.**
  - **The owner's words about a capture come first: he saw purple shots along the top of the screen in five captures
    (a second ship above the screen, HI counting, 1P standing) that the tools never look for. Look at the played
    picture itself, at the place and time he names, before anything else.**
  - **INVULNERABLE is the game's own switch now: bit 7 of the word at E0000** (0000:0C65: a hit does not kill), set
    in a player's game, cleared outside it (`menu.c gm_cheats`). No poke of the ship's record (E286A / E27FD held
    it in the new-ship state and cleared its flags). What made the second ship on the console: not found.
  - `gm_yield`: a sprite picture only in a pass over 3.5 frames old (`GM_YIELD_T`) - V21's 1.5 shook area 2's blocks
    on the console, where a picture there takes two frames.
  - The backdrop's colour out of a black screen waits 20 blanks with the colour RAM (`back_tick`): the grey frame
    between BEST PILOTS and the title (the board's own; two on the console).
  - Build: `COVER=/home/claude/rtwork/sat/game2k GAMECD=/home/claude/rtwork/gamecd10 sh bp.sh .../core_v1.txt <frames> <name>`.
  - The disk: ~650 MB free; `hurwork/ares` (7 GB, another project's runs) needs the owner's word.
- (17:00, V21:)


- docs/40: **V21** (kit `work_claude\game_v21`, `GM_VER` 21; the owner: "fix this stall please", "Start should add coins
  and A B or C start"). **Not on the console yet.**
  - **The stall** (area 3's demo + 423) is PF1 and PF2 taking each other's map: 3,567 names, 415 tiles, 2.4 M cycles
    in the model; cheaper names did not shorten it (four tries, docs/40 section 1). **`gm_yield`** (`main.c`;
    satconv's `SC_YIELD`, `sc_layers` / `sc_sprites`): at each blank of a long layers' pass the newest frame's sprites
    are shown, the kept VDP2 part, the colours and the sound commands done. Model: the whole picture stands 1 frame,
    the layers 7 (the console: maybe 10-14 - the screen's shake pauses). The names' lists are 4,096 (VDP1 VRAM
    0x60000), a long one written registers first, 48 names a layer in turn. CREDITS: `Y` sprite pictures shown, `Z`
    blanks found late.
  - **START tapped = a coin; A / B / C = the start** (`menu.c`).
  - **A scene can have a form no play ran: the launch scene's, on every other start frame with the buttons let go**
    (V18-V20: a quarter speed for 7 s in the model). `pg.c` keeps a resume answer of "none"; `plays/play_odd.lua`,
    **coverage `rtwork/sat/game2j`** (`COVER=`; bp.sh's default is still game2i - pass it). **`ghost` cannot see this
    class; `EXTRA=-DGM_FBLOG` + `pgrun.py` does. Test a start on two frames next to each other.**
  - Build: `COVER=/home/claude/rtwork/sat/game2j GAMECD=/home/claude/rtwork/gamecd10 sh bp.sh .../core_v1.txt <frames> <name>`.
  Waiting for the console: the Inner Caves demo, the keys, several starts, the CREDITS page (`Y`, `Z`, `FB`), the room's speed.
- (15:30, V20:)


- docs/39: **V18 on the console, nine captures** (the owner: "slow downs and glitches ... always the same spot", "the
  glitching in room ... is new", "Remove the toggle and make the arcade setting the default", "continue your fps work").
  - **The glitch always there: the picture stands still 8-12 frames 423 frames into area 3's demo** (all four attract
    captures; the game goes on). The slave on one picture - the model has it: 2.3 M cycles, 91 rows whole, 3,567 names
    made again, 417 new tiles, the picture the same before and after. **Not shortened in V20.** Costs in the model: 88
    cycles an entry gone through, 330 an entry changed, ~1,200 a new tile; the console about twice that. Next: the
    entry loop, or the sprites every picture and a layer's names + scroll together when its rows are done.
  - **The room (area 5's demo)**: MAME's frames 14,900-17,519 (`rtwork/frz/room5`, `list_room5.txt`) against the
    capture - the pictures are MAME's, the gates' flicker is the board's; **the game at 88 % there on the console, full
    speed in the model** (V17 in the model: 43-58 of 60). Not explained.
  - Play 55-60 pictures a second; area 2: 33 for 14 s (the slave). CREDITS: `T 0 S 0`, `R 00 CD 00`; **`CART 0015`:
    21 of the cart's 4 KB blocks of graphics not as loaded in 35 minutes** (do not call the cart faulty).
  - **Game V20** (kit `work_claude\game_v20`, `GM_VER` 20, pack `rtwork/gamecd10` = gamecd9 + G4.BIN): SHIP FLASH gone;
    the menu's white frame and wait gone (`key_hold`); `satconv.c`: only the new columns of a row when the scroll
    passes 8 pixels (and a shown row keeps its mark at the purge), a new cell's source read once against G4.BIN's sum
    (`rderr` / `rdbad`, no read back), `tm_key` (no gain in the model). Model, 14,000 frames: pictures over 400,000
    cycles 152 -> 17, frames with no picture 294 -> 66. **Check a change to the partial rows with
    `EXTRA="-DSLOWLOG -DSC_DBGCNT -DSC_PART_CHECK"` (vbad 0) and `shots.sh` + `shotcmp.py`; build with
    `GAMECD=/home/claude/rtwork/gamecd10`.**
  - **Read a capture with `tools/vid/odd.py` and `fps.py` first; hold a scene against MAME's (`scan.py`, `offmame.py`)
    before calling it a fault.** `tools/game/frz.lua`: where MAME's own picture stands still.
  Waiting for the console: V20 - the scroll's smoothness, the room, the Inner Caves stall (expected still there), the
  CREDITS page (`S nnnn ms`, `M`'s second word).
- (13:00, V19:)


- docs/38: **V18 on the console: "You fucked up the audio ... sound effects and cdda are totally messed up".** The
  capture: every effect the right samples at 1/7.83 of their speed, both sample rates alike, nothing above 2.8 kHz,
  the factor moving 0.33 % in 50 s - **the SCSP's sample clock at ~5,630 Hz and sinking; no register does that, and
  V18's sound code and SND.BIN are V17's** (its commands MAME's, Ymir's sound of both kits alike). **Not found: why
  the clock was slow in that run, and whether V18 has any part in it** - the owner is asked to start V17 again on the
  same console and card. The manuals: the SCSP runs at 22.5792 MHz, the PLL makes the sound clock; where from on the
  board is not in them (a forum post: from the CD unit's 33 MHz - with a Fenrir, the Fenrir's; an inference).
  **Game V19** (kit `work_claude\game_v19`, `GM_VER` 19): the SCSP's sample clock measured by its timer A - the
  loading screen's `SOUND CLOCK nnnnn` (wrong by 2 %: said, held 10 s), the CREDITS page's `SND <load> NOW <last> BAD
  <counts off by a tenth>`; and what the repository had past V18 (`pclean`, `gm_conv_hist`). **A capture's sound is
  compared with Ymir's (`YMIR_WAV`) by `tools/vid/sndrate.py` before the code is searched.** `tools/snd/cmdlog.lua` +
  `pgrun.py`'s `snd_<name>.txt`: the sound commands against MAME's.
  **The owner, 11:58: the Saturn restarted, V18 again - "This time the audio is ok."** That run, not the build: the
  console's side, once; what set it off not known. If it comes back, V19's SOUND CLOCK line and CREDITS page say when
  the clock went wrong. **The owner, 12:12: "I am going to continue using v18 for tests"** - console results are V18's
  until he says otherwise (V19 = V18 + the sound clock's figures + `pclean`). Waiting for the console: V18's open points below.
- (03:30, V18:)


- docs/37: **V17 played through on the console** ("still glitches, and red screens, and slow downs. No crashes";
  "the credits run at a very slow speed"; "invincibility doesnt work"; then "continue optimizing the code for better
  fps"). **Game V18** (kit `work_claude\game_v18`, `GM_VER` 18):
  - **the tile cells**: names no picture shows give their cells back (`tools/pic/satconv.c`: a row a layer a picture;
    no cell free: the blank cell and asked again; one search a picture). The holes, both red screens (`WHY 4`: the
    slave slow, not stopped) and area 1's slow pictures were this. **A test of the picture must let the attract mode
    run and then play: `tools/game/plays/play_late.lua` + `capture.lua CAP_NOPIC=1 CAP_POKE=1` + `m92ref M92_SAT=1
    M92_SRC=1 M92_NOPIC=1` built with `-DSC_NAME_PUT=` (docs/37 section 2); in Ymir `tools/ymir/late.sh` (the coin at
    11,700, the cheats from the menu) and `fullpad.py` (the whole game without a person).**
  - **the coverage** `rtwork/sat/game2i` (+ `open.txt`, 309): step 1's + MAME's own traces of four more plays
    (`tools/game/plays/`, logs `glog8`-`glog11`: the ending, games lost, CONTINUE, GAME OVER). **Code a play has not
    run is on the fallback, at a quarter speed on the console: a new scene needs a MAME trace (`coverage.lua
    COV_WIN=`, `covmerge.py`) - `covadd.py` cannot see the jumps through `[bp+0]`.** Check: `open_iter.sh` (ten logs).
  - **the pack** `rtwork/gamecd9` (`gfx_all4.txt`: + 196 sprite codes); `GM_G_AT` 0x025A8000, no G3.BIN.
  - the menu: cheats in mid-game, **SHIP FLASH** (the poke of 0xE2867 bit 2), the save record 76 bytes.
  - **shgen.py smaller and faster**: `gen_bad`, literals shared, `bra` slots filled, `--no-iret-entries`, `shopt.py`.
    **Check any change with `cd rtwork/sat && PG_CACHE_KB=96 sh tools/v33/pg_build.sh roms all pg1 hot100.txt && bash
    chk.sh pg1` (base `h_b3`, built with `--no-iret-entries`): 12 windows "irq-states same memory-off 0".** The speed:
    `tools/ymir/pgrun.py 14000` (56.9 with the boot; 59.6 without; V17 54.9).
  Build: `rtwork/game_ymir/bp.sh rtwork/sat/core_v1.txt <frames> <name>` (COVER / GAMECD default to game2i / gamecd9).
  **Open:** the layers a frame's scroll from the sprites in demo 1 (docs/37 section 7; `-DGM_PORT_LAG`, `-DGM_SPR_LAG`
  tried: both worse); the boot 3 s longer; the cart's graphics not checked while the game runs.
  Waiting for the console: V18 - the CREDITS page (`T nnnn S nn` should be 0), the ending, the speed.
  **The repository is past the kit** (`GM_VER` 19, docs/37 section 9): satconv's `pclean` (the letting go cheaper),
  `gm_conv_hist` (the slave's time a picture: `pgrun.py`). The next kit is V19; V18's build is `rtwork/kit18`.
- (5 Dec 2026, 23:50:)


- docs/36: **V16 on the console: "A lot better. Playable." - no stop** (the attract mode twice round, a game of area 1
  to its boss); 55-60 pictures a second in demo 1, 48-58 in play (`tools/vid/fps.py <capture> <from> <seconds>`). Two
  faults, set right in **V17** (kit `work_claude\game_v17`, `GM_VER` 17): the stop report at leaving a menu that was
  open over 3 s (the watches' clocks are set while `gm_where_m` >= 7: the menu, a disc read), and dots on the first two
  lines (the colour RAM written outside the blank: only changed colours now, `VCNT` watched). **Test the menu by
  leaving it after 5 s and after a change** (`YMIR_PAD="5000-5060:S,5200-5204:D,5260-5264:R,5330-5334:U,5700-5704:A"`).
  **Ymir shows no dots for colour RAM writes in the picture: keep every such write inside the blank.**
  Waiting for the console: V17 - the menu, the first lines, the CREDITS page (`PG ... R nn CD nn/n`). Then the speed
  (docs/35 section 6).
- (23:00, V16:)

- docs/35: **the owner's choice: "cart as checked storage with code running only from RAM. CDDA from CD unless data is
  being loaded" - and "Its got to be as close to 60fps as possible or the project fails."** hyousi_tutorial (Sega's
  developer documents, in Saturn_BootCamp) read: docs/35 section 1 says what was read and what not.
  **Game V16** (kit `work_claude\game_v16`, `GM_VER` 16; `rtwork/kit16`): the core (`rtwork/sat/core_v1.txt`, 296
  functions) in RAM-H, every other function a piece of the store `COLD.BIN` in the cart, copied into the cache (RAM-H,
  302 KB) by `tools/v33/pg.c` when its veneer is called; sums on every piece and on the resume table's blocks; the
  A-bus lock (`pgs.c`: cart reads and CD commands never together); repair from the CD; the fallback and the menu in
  RAM-H; G.BIN 32 KB up (`GM_G_AT` 0x025C6000). Build: `rtwork/game_ymir/bp.sh <core list> <frames> <name>` (build.sh's
  fifth argument is the core list now; `FAR=` not used), run and read: `tools/ymir/pgrun.py`.
  **Check any change to shgen.py or pg.c with `tools/v33/pg_build.sh` + `rtwork/sat/chk.sh <dir>` (PG_CACHE_KB=96):
  12 windows, "irq-states same memory-off 0".**
  **Speed is the open problem** (docs/35 section 6): 55 game frames a second in the console model, MAME 59.7; the
  model with no cache-miss cost holds 60, so the loss is the master's instruction count against its 4 KB cache. The
  list of what to do is there (copies and extu removed, compare + jump, byte reads, the top functions by hand).
  Nothing of it is done. Waiting for the console: V16 - docs/35 section 7.
- (20:40, before V16:)

- docs/34: **V15 on the console stopped in demo 1: single bits of the cart's contents had changed** (bit 4 of 16-bit
  words, eight 4 KB blocks, the same places as V14; the cart is an Action Replay 4 MB that runs 4 MB games - do not
  call it faulty). **The owner's direction: no program code in the cart** ("don't put it on the cart"; the cart for
  graphics read now and then, or no cart and the CD). `tools/carttest` (a cart test disc) is shelved, not sent.
  Measured (`tools/game/fprof`, `rtwork/fprof`): at most 571 KB of translated functions run in a 17 s window, 493-947 KB
  in an area; a core of ~600 KB + ~390 KB an area. **The plan (docs/34 section 4, the owner said go): a resident core,
  a block an area loaded from the CD into RAM-L at the area's start (the music is CD audio: no reads in mid-area), a
  missing function loads its block with a pause, the cart holds G.BIN / G2.BIN / G3.BIN only.**
  **Measured since (docs/34 section 5): that plan does not fit.** An area runs 780-1,250 KB of functions (six logs;
  the areas by the byte at E21D7), the ROM's 371 KB of data lie all through its 747 KB (the image cannot shrink in
  place): ~3.0 MB for the last area against 2 MB of work RAM. What fits: the code in small relocatable pieces, the
  core and the pieces in use in RAM (571 KB of functions in any 17 s), the pieces kept in the cart as a store -
  copied in when needed, checked by a sum, read again from the CD if wrong; nothing run from the cart. **Put to the
  owner; his answer decides. Nothing is built.** V15's work (docs/33) stays.
- (20:00, before that:)


- docs/33: **V14 on the console**: an address error on the master (PC = a V33 IP), the cart's contents changed - what
  changed them not known; 44-46 game frames a second; the title's faults. **The manuals read against the program**
  (Sega's are in MicroNut99/Saturn_BootCamp, the owner's central Saturn repository; the Developer Tool Kit CD's FAQ is
  an upload): six rules broken, set right in V15 - docs/33 section 2 is the list; **keep to it**: VDP2's cycle
  registers for CPU access to split VRAM (`4567 FEEE / FFFF FEEE / 0123 FEEE / FFFF FEEE`), one writer a shared word
  (through the cache) and the other CPU reading past the cache, the purge with the cache off, the SMPC's INTBACK from
  V-BLANK-OUT, a read of the SCU after its mask is written. Game V15 (kit `work_claude\game_v15`, `GM_VER` 15): those;
  the title's logo (satconv: PF2's rowscroll, PF2's group 2 by NBG1's per-character special priority); the master's
  copies of the palette, a rowscroll table, the sprite RAM (`glue.c publish / commit`, `GM_PSNAP / GM_RSNAP / GM_SSNAP`
  in WORK RAM-L's holes); `hot_v6.txt` (56 game frames a second in the console model, was 52); the cart's 4 KB sums and
  the stop report's second page (`tools/game/fsum.py`); nothing writes the cart after the load.
  **Check pictures with `tools/ymir/shots.sh` + `shotcmp.py` over many frames, not a few: about half of demo 1's are
  not MAME's in the console model** (docs/33 section 4: the slave reads tiles and sprites after the vblank, the board
  draws them as before it) - the next thing for the picture. And a new scene on the PC first: `capture.lua` with no
  input + `m92ref M92_SAT=1` (the title was never in a window: its coin came at frame 600).
  Waiting for the console: V15 - the stop or not (the report's two pages), the CREDITS page (SPEED, CART, K, N), the
  title, a capture.
- (17:30, before V15:)


- docs/32: **V13 on the console** (the owner's capture): the demos at 46 game frames a second (title 60; the console
  model in Ymir 51 - the master is too slow in the busy scenes, and `M92 FRAMES` on the report is vblanks given, not the
  game's speed); sprites gone for single frames (VDP1's list rewritten while drawn); four single-frame layer faults in
  the title, not found; the stop in demo 2 - **the blank's interrupt stopped coming, cause not found**. Game V14 (kit
  `work_claude\game_v14`): two VDP1 lists (`vdp1_list` / `vdp1_flip`), no interrupt inside a vblank's handler and no
  vblank without a Saturn blank (`glue.c` `v33_irq_vector` may return -1), CPU exceptions and an NMI of the master
  (the slave's NMIREQ) on the stop report with a second column, the SCU's mask never closing the game's four
  interrupts and written again after a quarter second without a blank, `SPEED nn LOW nn` (`gm_logic`) and two tests
  (X: `gm_test`) on the menu's CREDITS page, the loading line "R-Type Leo Loading v.14" in blue (`GM_VER`).
  **A capture is read frame by frame with `tools/vid`** (`VID_REF` = the lists and folders in `rtwork/mref`: `list_a/b/c.txt`
  with `snapa/b/c` - MAME's every frame 500-10,516; `scan.py`, `offmame.py`, then `sheet.py` for the eye; the csv files
  of the two captures are there too). The stress builds: `-DLAG_TEST=110` (a second blank a frame), `-DSTALL_TEST=3` /
  `4` (the master masked / an illegal instruction), `-DGATE_DEBUG`. The audit's open points: docs/32 section 4.
  Waiting for the console: V14 - BEST PILOTS and the lasers whole or not, the CREDITS page's SPEED with TEST 0-3, the
  report's two columns if it stops, a capture. **Next after that: the master's speed in the demos.**
- (16:00, before V14:)

- docs/31: **V12 on the console** (the owner's capture): the attract mode at speed; the status bar a line down at times;
  in the third demo a row of white dots in the sky (one tile's cell with bit 15 of its words clear) and the stop report
  25 s later (V33 0000:62FF, the master in the program). **Neither the dots nor the stop is found: they are the
  console's alone.** Game V13 (kit `work_claude\game_v13`): a picture's VDP2 part kept a blank (the sprites were a
  frame behind the layers; `upload()`, `PV[]`, two line tables a layer), the upload's order (registers and VDP1 first,
  colours last), PF1's group 2 on NBG0 with the special priority bit (the status bar by the line table), NBG2's timer
  split waited for in a loop; and the checks - `SC_VERIFY` (a new cell's source read twice, the cell read back),
  `gm_mem_check` / `sums.py` / SUMS.BIN (64 KB sums of the program, the ROM, COLD.BIN, G.BIN at the load, the stop and
  the CREDITS page), the master's SH-2 PC and PR and its stack's low mark on the stop report (`rtwork/kit13/game.map`
  names the function). `xlat.py --exit-dead` now reads the code the traces never ran for the flags it reads (the
  fallback runs it: 222 of 763 ways out keep flags; `--exit-dead-old` the rule before). docs/31 section 10: **the
  audit, what is done and what is not** - no PC run gives the program an interrupt in mid-frame, as the console does
  in 13 % of its frames.
  **Compare Ymir's pictures with MAME's (`tools/ymir/attcmp.py`, snapshots `rtwork/mref/snapa`: 0 pixels where a
  snapshot exists) after any change to the upload.** Waiting for the console: V13 - MEMORY RIGHT / BAD at the load,
  the status bar, the report or the CREDITS page's MEMORY line.
- The container's disk is the session's allowance and nearly full; other projects' run folders (`ojwork/sw1`,
  `hurwork/ares`) and old uploads hold it. Deleting them needs the owner's word.

- docs/30: game V12 (kit `work_claude\game_v12`) = V11 + the loading picture (`pack_load.py <picture> rtwork/gamecd8`
  -> LOAD.BIN; the owner's `splash_loading.jpg`, his art: never committed; the text upper left, no box - black over the
  picture since V13, the owner).
- docs/29: **V10 on the console failed** (title ~2 fps, no coin, demo ~1 fps, the stop report): the attract mode ran on
  the fallback, whole subroutines at a time. Game V11 (kit `work_claude\game_v11`): `OPEN=rtwork/sat/open.txt` (xlat
  `--open`, `tools/game/open_iter.sh` remakes it over all six logs), coverage `rtwork/sat/game2f` (`covadd.py`), pack
  `rtwork/gamecd8`, G.BIN at 0x025BE000. **Test the attract mode for minutes with no input (Ymir, 24,000 frames) and
  `ghost` on `glog7` (`NOPOKE=1`) after any change to the translation.** The console's MAME core is far slower than the
  model's: keep the fallback's count near nothing. Waiting for the console: V11 (START alone starts; the menu's CREDITS
  page shows the run's counts - a photograph of it).
- docs/28: game V10 (kit `work_claude\game_v10`) = V9 + the upload only what changed (`PSITES=rtwork/vsites/psites.txt`,
  run.sh's default; satconv `lchg`): upload ~23 k cycles a picture. `sp.sh` with `EXTRA2=-DUPCHECK` checks the skips.
  Next to measure: the ~1.5 % of game frames with no picture (not the slave's time).
- docs/27: game V9 (kit `work_claude\game_v9`) = V8 + the master's VRAM write counts (`VSITES=rtwork/vsites/all.txt`,
  run.sh's default; `tools/game/vsites.lua` makes the list): converting 140 k cycles a picture - layers ~15 k each,
  sprites ~57 k, upload ~48 k. `sp.sh` (`EXTRA2=-DSC_VGEN_CHECKALL`: every skipped row checked; `vbad` must be 0).
  A Ymir run needs ~2,000 frames before the game has loaded.
- docs/26: game V8 = V7 + the sprite loop rewritten. `EXTRA=-DSPRPROF` + `rtwork/game_ymir/sp.sh`: the slave's parts.
- docs/25: game V7 (kit `work_claude\game_v7`): docs/24's slave work, the pack `rtwork/gamecd7` (`gfx_all3.txt`: + the
  run without MAXIMUM POWER and the two-player run), G3.BIN in VDP2 VRAM 0x30000, player 2. Waiting for the console:
  the sound, the title, the intro, two players, the stop report if it freezes.
- MAME logs for the PC check: also `glog5` (`NOPOWER=1`), `glog6` (`NOPOWER=1 TWOPLAYER=1`), `glog7` (no input, 22,000 frames, `NOPOKE=1`).
- Build (up to V15): `rtwork/game_ymir/run.sh` with `COVER=rtwork/sat/game2f GAMECD=rtwork/gamecd8 HOTLIST=rtwork/sat/hot_v5.txt`
  (`TRACKS=` the test tones for Ymir); the PC check `tools/game/ghost_build.sh <roms> <cover> <out>`, logs `glog2`
  (step 1), `glog3`, `glog4` (`NOPOKE=1`).
- The pack is RTG2 (`pack_game.py <gfx roms> rtwork/gfx_all.txt <out>`: G.BIN + G2.BIN).
- Memory: the cart is full (COLD.BIN 1,818,672 of 1,826,816 bytes - conv.sh stops the build past it; G.BIN 0x025BE000-0x027F8000, hash keys 0x027F8000); RAM-H ~11 KB free;
  VDP2 VRAM 0x20000-0x2FFFF the resume hash, 0x30000-0x3FFFF G3.BIN (56.2 of 64 KB), 0x65000- G2.BIN (105 of 110.6 KB); VDP1 VRAM 0x70800- free.
