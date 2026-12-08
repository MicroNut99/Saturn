# 49 - The sprites' list made by the master; V29

7 Dec 2026. The owner, to docs/48's two ways on: **"Option2"** - the sprites' list built by the master.

## 1. What the master has to spare

The model, Inside of Ruins' platforms (`fullpad` to 43,950, built with `-DGM_SPARE_FROM=40950`; `pgrun.py` prints
`gm_spare` with `SPARE_FROM=`): the master spent **142,278 k cycles in its wait loops over 845 blanks - 168 k a frame**,
38 % of it. A sprites' list costs the slave ~28 k there in the model (the console: S 53-75 k).

## 2. What it does

- `glue.c commit`: the sprite RAM's copy (the entries with a row on the screen) is made every frame now - up to V28
  only when the slave was busy.
- `main.c gm_spr_master`, called from `v33_idle` (the master's wait loop, after the commit): the newest frame's list
  from that copy - `sc_sprites` into the sprite cells, `vdp1_list` into the list VDP1 is not on. Its time is not
  counted as spare.
- **The slave**, after its layers: if the master's list of this frame (or a newer one) is made, nothing more; if not,
  it waits while there is time and makes the list itself from line 176 (`SPR_LINE`), in the blank, or when a blank
  has passed since it took the frame - a busy scene where the master has no time left, the menu. So a picture never
  waits on the master: at worst it is as V28.
- One maker at a time (a TAS lock); a list is ready (`gm_spr_ready`) until the slave's upload names it in the blank
  (`gm_spr_done`); no list is made while one waits. A maker that is not the one before purges its cache: the sprites'
  state is read fresh.
- **satconv's hash table in two halves** - the tiles' 8,192 places, the sprites' 8,192: the slave makes tile cells
  while the master makes sprite cells, and open addressing in one table moved entries of both kinds. PC: the 12
  windows 0 pixels off.
- SCREEN DIAGS: `S` is a list's making, whoever made it; **`M`** (end of the second line) - lists the slave had to
  make itself in that second. B now includes the slave's wait for the master's list.

## 3. Checks

- PC (`m92ref M92_SAT=1 M92_SRC=1`, satconv with the split table): the 12 windows 0 pixels off; 23,700 frames
  (`vcapl2`, `M92_NOPIC=1`) 0 off and frame for frame as before.
- Model, Inside of Ruins (`fullpad` to 43,950, from blank 40,950 - the platforms):

| | V28 | V29 |
|---|---|---|
| sprite lists the slave made itself | all | **25 of 841** |
| the slave a picture in Area 5 (`area byte 4`) | 164 k | **127 k** |
| pictures in Area 5 / over a frame | 3,010 / 0.9 % | 3,146 / 0.4 % |
| the master in its wait loops, a frame | 168 k | 99 k |
| the game's frames a second, whole run | 58.6 | 58.5 |

  A list costs the master ~26 k cycles in its own time there; its wait loops lost ~69 k a frame (the list, and the
  game's code coming back into its cache after it) - 22 % of the frame still spare in the model.
- Model, the attract mode (12,000 frames): 56.1 game frames a second (V28 56.3); the master made 3,481 lists, the
  slave 5,719 (the demos keep the master busy - the slave makes them as before). vbad 0, no picture short of a cell.
- Pictures against MAME, demos 1-2 (`shots.sh` + `shotcmp.py`, 300 frames, `-DDIAG_DEF=0` - the figures off), the
  same frames for both builds: **V28 136 equal, 72 over 3,000 pixels, 2 over 10,000; V29 166 equal, 39 over 3,000, 1
  over 10,000** (the same scene change at 7,180 in both). The sprites are made from the copy taken as the frame ended
  every frame now; V28 read the sprite RAM itself whenever the slave was waiting.
- The menu (`YMIR_PAD`, opened at 4,000, MUSIC PLAYER, left with B): as V28; the master makes no list while it is open.

## 4. V29

Kit `work_claude\game_v29` (`GM_VER` 29, coverage `game2k`, pack `gamecd10`; `build\game.iso` md5 `4e5cf301...`):
V28 + this + sprite commands written as longs (docs/48).

**What it will not do / what to watch:** the console's master has less time to spare than the model's (the model
is ~1.4 x fast for the slave; the master's figure on the console is not known): if `G` drops below 60 where V28 held
60, the master is paying for the lists. `M` high in a stretch means the master had no time there and the slave made
them as before. The layers (`L`) are as V28.

## 5. V30 - the final build's loading screen

The owner: "For the final build please change the top line of the splash screen to say: Loading... Remove the bottom
line regarding: Sound 44099". `main.c`: the first line `Loading...`; the `SOUND CLOCK` line gone (its warning stays,
shown only when the clock is wrong). The version is on the stop report (`GM_VER` 30). Otherwise V29. Kit
`work_claude\game_v30` (`build\game.iso` md5 `31b9dcc8...`).
