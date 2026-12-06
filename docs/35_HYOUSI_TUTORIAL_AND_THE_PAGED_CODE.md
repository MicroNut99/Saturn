# 35. hyousi_tutorial read; the code out of the cart (V16); where the frames go

5 Dec 2026. The owner sent `hyousi_tutorial.zip` ("it wasn't easy to get": Sega's developer documents as HTML, the
English set, now in [MicroNut99/Saturn_BootCamp](https://github.com/MicroNut99/Saturn_BootCamp)) and chose the way on
from docs/34: **"cart as checked storage with code running only from RAM. CDDA from CD unless data is being loaded"**
(a version with no cart at all: perhaps later).

## 1. hyousi_tutorial: what was read

The archive is 2,696 pages, 2.95 M characters of text. **Read in full:** the System Program User's Manual, the SMPC
I/F manual's guide, the CD Communication Interface manual's guide (sections 1-6: the CD block's registers, commands,
drive states, buffer, selectors, file system), the File System library's guide and appendices, the Stream System
library's guide and notes, the PCM / ADPCM playback library's guide, the Sample Game Program manual, the Software
Creation Standard, the Boot ROM manual, the Disc Format Standard's boot system chapter; of the DMA, cache, interrupt and
memory libraries their guides. **Scanned by keyword only** (cartridge, refresh, main CPU, caution, prohibited): the
SCSP manual, the rest. **Not read:** the function-by-function references, the VDP1 / VDP2 / SCU / SMPC hardware manuals
here (the same manuals as the PDFs of docs/33), the MPEG and branch-playback libraries, the SGL tutorial and
reference, the sound tools' manuals, the authoring tools' manuals, the backup and peripheral standards.

The set is of 1995-96: **it has nothing on a RAM cartridge as work memory** - "cartridge" in it is a game ROM, the
backup RAM cartridge or the MPEG card.

### What it says that bears on this program

| What | Where | For us |
|---|---|---|
| "Normal software is not loaded into the work memory at once and executed, but is divided into modules, and the module is loaded and executed whenever necessary. The part that resides in the work memory is only the part that performs initialization and loads and executes each module" (the kernel) | Sample Game Program manual, 8 | the owner's direction is Sega's own: a resident core, the rest brought in when needed |
| The CD block has a buffer of 200 sectors; a file is read ahead into it while the program runs (`GFS_NwCdRead`, the server function called in the main loop); sectors can stay in it and be taken again (`GFS_GMODE_RESIDENT`, resident streams), and the host can write sectors into it (`CDC_PutSctData`) | File System 5.2, Stream System 4.5, CDC 5-6 | for a version with no cart: 400 KB of store that is not the cart; whether it can be read while CD audio plays is not said - the console's to show |
| CD audio and data cannot be read together: "music playback (CD-DA) and sector read (CD-ROM) are handled with the same command"; a file read while a stream plays needs the drive paused first; standard speed is set by itself for CD-DA | CDC 1.3, 4; Stream System 5.2 | as the owner put it: CD audio unless data is being loaded |
| Music from the data track instead (CD-ROM XA ADPCM through the stream system) costs 29-33 % of the CPU in stereo, PCM 10 % | PCM / ADPCM library, table 2.2 | not for this game: the master has no time to spare |
| Commands to the CD block: at most 30 in any 6.7 ms; **no polling by commands** - the periodic response, the interrupt flags (`PEND`: the play range's end) are for that; a command of the same end flag only after the last has ended; after a command with a data transfer wait for `DRDY` before ending it | CDC 3.2, 3.4 | snd.c asks the status by a command four times a second for a song's loop: within the count, but `PEND` is the way meant. Not changed in V16 |
| The SCSP from the main CPU: **16-bit access only**; no access in the 30 µs after its reset is let go; "be sure to set 1 to MEM4MB and 0 to DAC18B" before the sound RAM is written | SCSP manual 1, 3 | snd.c wrote 0x25B00400 and 0x25B00401 as two bytes, after the sound RAM. V16: one word, before the RAM and again after the 68000 is started |
| The SCU's interrupt mask: "if an SCU interrupt occurs during processing, the interrupt may disappear (SCU specification)" - said of the system's own routine that writes the mask | System Program manual, SYS_SETSCUIM / SYS_CHGSCUIM | the Boot ROM's handler and ours write the mask at every interrupt's start and end. A blank lost that way is one frame late, not the stop of V13 (where they ceased) - noted, not changed |
| SMPC: no command in the 300 µs after V-BLANK-IN; none from the INTBACK to the next V-BLANK-IN; **the INTBACK 14 ms before the V-BLANK-IN** it is for | SMPC I/F 4.2.3 | V15 issues it in V-BLANK-OUT: 14.2 ms before, at 224 lines - right, with 0.2 ms to spare |
| After the boot the master's vectors are at the top of work RAM, the slave's at + 0x400; illegal instruction and address error are endless loops by default; default stacks 06001000-06001FFF and 06000E00-06000FFF | System Program manual 1.1; Disc Format 4.3 | as the program has it |
| A disc must have a CD-DA track; START pauses; A + B + C + START is the reset to the title | Software Creation Standard | the disc has; the menu is on START; the reset is not there |

## 2. What the cart's changed bits look like

V15's eight changed 4 KB blocks (docs/34) were at `0248B000`, `024AB000`, `024CB000`, `024EB000`, `0258B000`,
`025AB000`, `025CB000`, `025EB000`: the same place 128 KB apart, twice, 1 MB apart - one address seen through three
address lines - and every change was bit 4 of a 16-bit word. Two of the blocks are in G.BIN, not in code. That is not
memory forgetting; it looks like a write that was never asked for. Sega's FAQ (docs/33) has: "program so that reads
from the CD and reads from the cartridge do not overlap" - and this program's slave talks to the CD block (the song's
start, its status four times a second) while the master ran its code from the cart, every instruction a read. **Not
proven.** V16 makes it impossible: one lock for the A-bus, held by whichever CPU reads the cart or talks to the CD
block.

## 3. The design (V16)

- **The core**: the functions called most, linked into WORK RAM-H as before; they call each other directly.
- **The pieces**: every other function, each one a piece of a **store** in the cart: 16 bytes of header (its number,
  the count of its own addresses, its length, two sums), its code, the places of the addresses inside it. No piece runs
  where it is stored.
- **The veneer**: each piece has 16 bytes in RAM-H that every caller jumps through: to the piece's code when it is in
  RAM, else to `pg_fault`.
- **The cache**: the rest of RAM-H. `pg_load` copies a piece in (its sums checked as it is read; read again twice if
  wrong; then put right from the CD), adds where it now is to its own addresses, points its veneer at it.
- **When the cache is full**: the pieces not used lately go (a pass every few seconds points every veneer at `pg_fault`
  again, which then only marks the piece used: so each piece has an age), the rest are moved together. The stack is
  searched for return addresses: a piece it returns into stays where it is.
- **The resume entries** (11,335: a block inside a function where the dispatcher goes on) are a table in the store, in
  256-byte blocks of 31 with two sums; the last 256 answers are kept in RAM.
- **The fallback** (MAME's core in C, 80 KB at -O2, less at -Os): it runs about once a frame - resident in RAM-H.
- **One tail for all**: every function had its own copy of three tails (`.ex` to the dispatcher, `.iq` an interrupt
  taken, `.ns` a call that came back elsewhere - nothing in them is the function's own). They are once in RAM-H now
  (`gen_ex`, `gen_iq`, `gen_ns`): the code is 18 % smaller, so the store fits the cart (1,557 KB of 1,859) with every
  function in it, and a cache of the same bytes holds more.
- **No literal for the state**: the struct's address comes from GBR (`stc gbr,r1`), `v33_unwind` is a byte of it.
- **Far pieces** (`shgen.py --far`, `COLD2.BIN` read from the CD when called): made, checked, **not used** - the
  functions no recorded run calls (144 KB) looked like the ones to leave on the disc, but the Saturn's attract mode
  called 30 of them in two minutes (the game's options are not MAME's defaults). With the tails shared there is no
  need.
- **The sums**: `s1` the longs' sum, `s2` the sum of `s1` as it grows - a bit set here and the same bit cleared there
  do not cancel.

`tools/v33/shgen.py --paged`, `pg.c`, `pg_s.s`, `pg.h`, `pgsum.py`; `rt_run.c -DV33_PAGED`.

## 4. Measured before building: does it fit?

The PC host with every function's use marked by the second (`tools/game/fprof` with 64-vblank windows; the six
recorded runs, one and two players, ~20 minutes each; `rtwork/pg/sim.py`):

- the code used in one second: 243 KB typically, 400 KB in the busiest 1 % of seconds, **474 KB at most**; about 546 KB
  of RAM-H is left for the core and the cache;
- with a core of 200 KB and a cache of 318 KB: 1.0 to 2.4 ms of loading a second on average (Sega's figure for the
  cart, ~25 clocks a word: 0.45 ms a KB); the worst second ~50 ms (three frames' worth, in that second); about 3 % of
  seconds have more than a frame's worth - where a scene's code first comes in.

## 5. Checked

- **Against MAME, on the PC** (`tools/v33/pg_build.sh` + `rtwork/sat/chk.sh`: the paged build on the SH-2 simulator,
  its store in the same binary, **a cache of 96 KB** - far too small, so that it is gone through all the time, pieces
  dropped, moved and kept where the stack returns into them): all 12 windows, every interrupt's state and the memory
  at the end equal to the PC's run, with and without far pieces. The first try found the one real fault: the blocks
  the stack returns into are the last that came in, at the cache's end, and what was freed below them was lost -
  the room below is used now.
- **In Ymir, the console model**: 24,000 frames of the attract mode with no input (2,860 pieces brought in, 2.6 MB;
  the cache gone through 20 times; nothing read twice). Pictures against MAME at 30 frames of the title and demo 1:
  21 equal, 9 not (docs/33 section 4's order, as V15).
- **The repair** (`EXTRA=-DPG_TEST_FLIP`: bit 4 of a word changed every 64 KB of the store after the load): 14 reads
  made again, 7 pieces read again from the CD, none bad, the game going on; the menu's CREDITS page shows the counts
  (`PG <pieces> <KB> G <times the cache was gone through> R <reads again> CD <from the disc>/<bad>`).
- **Not checked: the console.** Nothing here has been on it.

## 6. Speed: where the frames go

The owner: "Its got to be as close to 60fps as possible or the project fails."

The measure is the game's own frames (`gm_logic`: a vblank that finds a new frame ready, docs/32), by spans of 64
blanks (`main.c gm_speed_hist`, read by `tools/ymir/pgrun.py`). **MAME's own run of the attract mode shows 59.7 a
second** (`ghost GLOGIC=<file>`: the board never slows there). In Ymir's console model, the same 24,000 frames:

| Build | The game's frames a second | The slowest spans |
|---|---|---|
| V15 (615 functions in RAM-H, the rest run from the cart) | 54.8 | least 35 |
| V16 (no code in the cart) | 55.2 | a tenth under 47, least 22 (demo 3) |

V16's slow spans are not the loading: demo 3's worst spans load nothing. And the console has been slower than the
model (V14: 44-46 where the model said 52).

**What the model says the time is** (the same disc, the memory's cost changed, 14,000 frames; 54.9 as it is):

| Changed | Frames a second | Spans under 50 |
|---|---|---|
| as the console (RAM-H 9 cycles a cache miss, RAM-L 59, the cart 106) | 54.9 | 16 of 171 |
| RAM-L as fast as RAM-H | 56.1 | 7 |
| the cart as fast as RAM-H | 55.6 | 13 |
| a RAM-H miss 1 cycle | 57.3 | 4 |
| every miss 1 cycle | 57.6 | 4 (the same four, one a cycle of the attract mode) |

**With no cost for cache misses the game holds 60 in every busy span.** The master runs ~173,000 SH-2 instructions a
frame in the busiest part - a frame has 477,000 cycles - and loses the frame to its 4 KB cache: the translated code
is far bigger, so nearly every line of 16 bytes it runs is fetched again. That cost goes with the number of
instructions run, whatever they are. So the way to 60 is fewer SH-2 instructions for the same V33 work:

- 14 % of the instructions run are register copies and 8 % are `extu` (`rtwork/pg`: the checker's profile by
  instruction): a pass over each function's instructions that removes what the next instruction makes useless;
- a compare and the jump after it, when a block's edge is between them, go through the struct (a store, a load, two
  tests, a branch);
- a byte from memory is five instructions (`mov`, `add`, `xor #1`, `mov.b`, `extu.b`);
- the first three functions of the profile are 20 % of the instructions (`F_34285`, `F_341d7`, `F_04772`): written by
  hand they would be a fraction (`tools/v33/nat`, docs/11).

**None of that is done.** V16 is the build that no longer runs the cart; its speed is V15's.

## 7. For the console (kit `work_claude\game_v16`)

`game.cue` + `game.bin` (the disc with the songs); `build\game.iso` md5 `5fff96a763bd5b2a709edbf6f85e7789`.

- Does it stop? If it does: the report's two pages. A stop by the paged code is an illegal instruction of the master
  with R4 the reason (1 a piece's sums wrong on the disc too, 2 no room in the cache, 3 the resume table's sums) and
  R5 its value.
- The CREDITS page in a demo: `PG ... R nn CD nn/n` - reads made again and pieces read from the disc should be 0: a
  number there is the cart's contents changing still. `CART nnnn` as before. `SPEED nn LOW nn`.
- Does the music stop and start again by itself (a piece put right from the CD)?
