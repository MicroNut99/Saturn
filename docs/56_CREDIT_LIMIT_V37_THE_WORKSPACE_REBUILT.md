# 56 - CREDIT LIMIT; V37; the build workspace rebuilt

8 Dec 2026. The owner: "Add a limited credit count as an option in the pause menu" - and, told that V30's build
workspace (`rtwork`: the coverage, the open list, the pack, the core list) had gone with the old container: "REbuild it".

## 1. V37 = V30 + CREDIT LIMIT

- **The option**: `CREDIT LIMIT` in the options (START held), under CONTINUE: `FREE` (as before), or 1-9.
  - With a limit, the coins START, X / Y / Z and pad 2 put in are counted. Both pads share one count. Past the limit, a
    coin does nothing (`menu.c coin_ok`).
  - The count starts again once a player's game is over and no credit is left: the game's state goes from a game (9)
    to 0 with the credits at 0. It does not start again between a coin and its start: the credits are 0 there before
    the game's state is 9.
- **Saved** in the option byte V18's SHIP FLASH left unused (`gm_opt[7]`), as `C0h + n`. A record from V30 or before
  reads as FREE (`save.c`).
- The options are 13 rows now: 10 lines apart from line 50, was 11 from 52.
- `GM_VER` 37. Everything else is V30's, SCREEN DIAGS on by default included (V30's default; the owner's saved choice
  stays as saved).

**Checked in Ymir** (the console model `YMIR_T`, the 4 MB cart; game page E at `_v33_e`, the credits at
`_v33_e + 3Ch`, words stored byte-swapped):

| run | result |
|---|---|
| FREE, three coins on the title | CREDIT 3 |
| LIMIT 1, three coins | CREDIT 1 |
| LIMIT 1, a coin, the start (A), a coin in play | credits 0 (the second coin refused) |
| the same, no input to GAME OVER (~frame 9,000), the attract mode, two coins at 18,000 | credits 1 (a new allotment, still held to 1) |
| the attract mode, 14,000 frames (`pgrun.py`) | 56.5 game frames a second with the boot, median 60 a span; the fallback 670 times, the longest 1 instruction |

On the console: not yet.

## 2. The workspace rebuilt

What was lost (docs/52): the coverage `game2k`, `open.txt`, the pack `gamecd10`, the core list. What the V30 disc
(`work_claude\game_v30\build\game.iso`) gave back:

- **The data files** (PRG.BIN, G.BIN, G2.BIN, G4.BIN, LOAD.BIN, SND.BIN) straight from the ISO: `rtwork/gamecd10`.
- **The core list**: the 293 functions of `gen_ftab` whose entry is in RAM-H code, not a 16-byte veneer. There are
  also the 3 regions no call starts that V30 had in the core (`F_03daf_0000`, `F_04490_0000`, `F_306e6_3000`).
  Together that is `rtwork/sat/core_v30_296.txt`.
- **V30's blocks and subroutines**: the resume table at the store's end, read out of COLD.BIN (12,858 blocks: PS:IP and
  the piece or core address that resumes each), the veneers (1,816 pieces' names) and `gen_ftab`
  (`rtwork/v30/blocks_v30.txt`, `pieces_v30.txt`, `core_from_v30.txt`). Of its 1,946 pieces, 130 have no veneer:
  they are the regions no call starts, named here by their first block (`rtwork/v30/pseudo30.txt`).

**The coverage** was made again from MAME:

1. Every play's log again (`rtwork/tools/glog.sh`, `jobs.txt`): glog2-glog12 and the ten `play_odd` logs (godd1-10).
2. `ghost` run over each with **`FORCECORE=0,999999999`**: every interrupt placed at MAME's very instruction from
   MAME's core. So the whole run goes through `v33_host_step`, and `COVOUT` writes every instruction and every way the
   game went: indirect jumps, returns past a call, interrupts. The runs on the translation only see the code the
   fallback ran. (An empty translation does not work: the wait loops are the translation's, and with none the game
   waits for ever.) All 21 logs through, every interrupt placed exactly.
3. `covmerge.py` (+ the old `game2f`) -> `cov/full2`; **`covfrom.py`**: the instructions of V30's 12,858 blocks
   (each walked as xlat makes a block) -> 34,628 instructions; **`flowfit.py`**: the ways fitted to V30's structure:
   - left out: a way making a block or a subroutine V30 did not have;
   - left out: an indirect jump or a return past a call that would put a block into a subroutine coming before the one
     V30 resumes it in. xlat's resume list takes the first subroutine holding a block, the ones a call starts first;
   - added: an `irq` way to each of V30's subroutines no way starts (40), a jump's way to each of V30's blocks no way
     makes (95), and an IRET's way for the 6 returns past a call that V30 saw and the new runs did not.

   -> `cov/v30f`.
4. `open.txt`: the 297 of before + 18 the runs called from the fallback (315). A run of every log with `CALLEES` on
   the new translation adds none.

**Against V30** (`cmp.sh`: the build's resume table and pieces against the V30 disc's):

| | V30 | rebuilt |
|---|---|---|
| blocks | 12,858 | 12,858, the same |
| the subroutine each block resumes in | | the same, all 12,858 |
| functions | 296 core + 1,946 pieces | the same |
| pieces the same size | | 1,749 of 1,946 |
| COLD.BIN | 1,629,316 | 1,639,372 (+0.6 %) |
| 0.bin | 454,020 | 454,740 (V37's C included) |

Not byte for byte, and it cannot be. The 197 pieces of another size keep flags live in other places. The flags live
after an indirect jump or a return come from the ways seen, and the new runs saw other ways than V30's coverage had:
175 pieces are larger (more flags kept), 22 smaller.

**The PC check** (`ghost` on `v30f` with the 315, every log, the translation running): the same states off as the
old coverage's runs, log for log (glog10 62, glog2 27, glog5 36, glog6 34, the rest 0-6: MAME's sound interrupts),
reads and writes off 0. The fallback runs 0-20,187 instructions a log; glog8 (the ending), 52 million on the old
coverage, is 14,739.

## 3. Rebuilding (from now on)

```
# the coverage (rtwork/cov/v30f.pcs/.flow): see section 2; the build:
cd tools/game/sat && SH_BIN=/home/claude/rtwork/shbin VSITES=/home/claude/rtwork/vsites/all.txt \
  PSITES=/home/claude/rtwork/vsites/psites.txt OPEN=/home/claude/rtwork/sat/open.txt HEAP=36864 \
  sh build.sh /home/claude/ext/jo /home/claude/rtwork/gfx /home/claude/rtwork/cov/v30f /home/claude/rtwork/gamecd10 \
  /home/claude/rtwork/sat/core_v30_296.txt
```

`rtwork` (less the MAME logs, which `glog.sh` makes again) is backed up to the owner's PC:
`work_claude\rtwork_backup\rtwork_v37.tgz`. Unpack it into `/home/claude` in a new container. It holds game data:
never committed.

Kit: `work_claude\game_v37`.
