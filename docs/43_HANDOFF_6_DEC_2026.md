# 43 - Handoff, 6 Dec 2026 (evening)

For the next AI (the owner: "make a handoff for Opus because we may not talk again for sometime"). Read `CLAUDE.md`
first, then docs/40, 41, 42 and this. The owner's last word on the day: "You did good this time."

## 1. Where things stand

- **The last kit is V23**: `S:\!\Saturn\work_claude\game_v23\game.cue` / `game.bin` (the songs in it; `build\game.iso`
  md5 `1f5c2031...`; the container's copy `rtwork/kit23`). **The owner has not tested it.** `GM_VER` 23, coverage
  `rtwork/sat/game2k`, pack `rtwork/gamecd10`. Its default is 5 lives.
- **The repository is one step past the kit** (`GM_VER` 24, commit `a392efe`, **never built**): the default back to 3
  lives ("3 lives default to start then. Just like the arcade"; CONTINUE on and AUTOFIRE on stay), and the CREDITS
  page's `PIC L nnn S nnn U nnn` - the slave's time a picture (layers, sprites, upload; a mean of the last 64, in
  thousands of cycles; a frame is 447). Build it and run the usual checks before it is a kit.
- V22 on the console (the owner's captures `19-45-23`, `20-07-37`): **INVULNERABLE by the game's own switch is right**
  - no second ship, the 1P score counts. The ruins (area 5) are not smooth.

## 2. What is open, most pressing first

1. **The ruins (area 5) on the console: 37-48 pictures a second all through** (`fps.py` on `20-07-37`: mean 41.9;
   57-60 elsewhere). Two things:
   - the once-a-second hitch - the map's strip every 64 pixels - is shortened in V23 (docs/42), not gone;
   - the level as a whole: **an inference, not a measurement** - the slave needs near a frame a picture there (the
     model: 180 k cycles a picture, the console about 2.2 times the model). The console's own figures: the `PIC`
     line, opened in the ruins, and `SPEED nn LOW nn` / `FB` (is the game itself slow there? the room ran at 88 %,
     docs/39 - never explained).
   - **Where to look next** (read, not yet measured): `satconv.c layer()` clears and refills `ly->line[]`, 224
     lines, for every layer in every picture (lines ~427-460), and when a layer's parts changed - every frame of a
     scroll - `main.c upload()` writes 224 x 2 words of line scroll table for NBG0 and NBG1 over the B bus (~line
     545). A layer with nothing changed costs ~21 k cycles in the model, and docs/42's "1,100 cycles a row not
     explained" may be this fixed cost spread over the rows. The idea: when no part has rowscroll (only the title
     does), leave `line[]` alone and let `upload()` and NBG2's split work from `lpart` (first line, last line, map,
     X, Y); a layer of one part needs no line table at all. `m92ref.cpp` reads `line[]` on the PC - keep it filled
     there. Check as docs/39 says (`shots.sh` + `shotcmp.py`, the PC's 0 pixels, `-DUPCHECK`).
2. **5 lives puts 93,295 instructions on the core in a `late.sh` play** (3 lives: 8,618): code no play ran. The
   owner's console has 5 lives saved. `EXTRA=-DGM_FBLOG` + `pgrun.py` names the places; then a MAME trace with that
   DIP (`coverage.lua`, `covmerge.py` -> `game2l`). `ghost` cannot see this class (docs/40 section 4).
3. **ENTER YOUR NAME's keys (docs/42 section 4) have never run anywhere**: A / B / C take the letter, up = right, down
   = left, a tap of START finishes. The console is the first test.
4. **What made the second ship above the screen (docs/41) is not found**; with the cheat's pokes gone it is gone on
   the console. If purple shots come back along the top line, it was not only the cheat.
5. The Inner Caves stall (docs/40): sprite pictures now only in a pass over 3.5 frames old (docs/41) - on the console
   the ships should move again part-way through it; not seen there yet. The background still stands.
6. From before: the room at 88 % (docs/39), the cart's blocks changing (counted, not repaired), other scenes with a
   form no play took (docs/40).

## 3. How the owner works - what this day taught

- **What he says about a capture comes first.** He named purple shots along the top of the screen in five captures;
  `odd.py`, `fps.py` and the MAME comparisons look for stalls and speed and never at a played picture. Go to the time
  and place he names, look at the frames themselves, then use the tools.
- **Say what a fix will not do before he tests it.** V21's sprite pictures shook area 2's blocks on the console (the
  model's timing set the threshold); V23's ruins fix is partial. He would rather hear it first.
- **He asked for the hit test to be skipped, not the ship poked - and the game had a switch for it** (bit 7 of E0000,
  0000:0C65). MAME's debugger (`dasm`, taps from Lua: `rtwork/intro/p2/rd.lua`, `d.lua`) finds such things in minutes.
- Console results decide; the model (Ymir with `YMIR_T`) is about 2.2 times faster than the console for the slave.
- He tests each kit at once and sends 60 fps captures (the picture: `crop=1314:1076:297:4`).

## 4. The container (it does not last; the repository and `S:\!\Saturn` do)

- Build: `cd /home/claude/rtwork/game_ymir && COVER=/home/claude/rtwork/sat/game2k GAMECD=/home/claude/rtwork/gamecd10
  sh bp.sh /home/claude/rtwork/sat/core_v1.txt <frames> <name>` (`EXTRA="-DSLOWLOG -DSC_DBGCNT"` etc.); the result in
  `tools/game/sat/out/`. Checks: `pgrun.py 14000` (19,400 reaches the ruins' demo), `late.sh 24000` (a played game with
  the cheats), `shots.sh` + `shotcmp.py`, the PC's `m92ref` (docs/40 section 2), `pg_build.sh` + `chk.sh` after a
  change to `pg.c` / `shgen.py`, `open_iter.sh` after new coverage.
- A kit: `game.iso` + `tools/snd/make_disc.sh` to `S:\!\Saturn\work_claude\game_vNN\build\`, then on the owner's PC
  `ISOTOBIN_C=$HOME/mnt/Saturn/joengine-master/Compiler/COMMON/JoEngineIsoToBin.c TMPDIR=$HOME sh build/make_disc.sh
  build/game.iso $HOME/mnt/Saturn/music/mdplus .` in the kit's folder.
- The Saturn BIOS is an upload of the session (never committed); a new session needs it again, and the ROM set, MAME
  0.264 (`apt install mame`), the owner's sh-elf gcc and Jo Engine (docs/07, docs/18).
- `rtwork/` (coverage `game2i`-`game2k`, the MAME logs `glog2`-`glog13`, `mref`, `gamecd10`, `cov/`, `intro/`) is not
  in the repository: game data and derived files. If the container is gone they are remade by the tools the docs name
  (docs/05, 17, 37, 40); it takes hours.
- The disk was at 99 % (about 400 MB free). `hurwork/ares` (7 GB, another project's runs) is the big item; the owner's
  word is needed to delete it.
