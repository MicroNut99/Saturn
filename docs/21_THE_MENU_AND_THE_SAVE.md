# 21 - the menu and the save: game build V4 (4 Dec 2026)

Kit `S:\!\Saturn\work_claude\game_v4\` (`game.cue` / `game.bin` with the songs, made on the owner's PC by
`tools/snd/make_disc.sh`; `ymir_menu.png`). Game data, never committed.

## 1. The pad (`menu.c`)

| Saturn | R-Type Leo |
|---|---|
| A, C | fire (button 1); AUTOFIRE: 7.5 shots a second while held |
| B | the force (button 2) |
| X, Y, Z | a coin |
| START tapped | player 1's start (sent when let go, six frames) |
| START held half a second | the menu: the game paused |

## 2. The menu (`menu.c`; R-Type Leo 32X MD+FX's, its docs/08, 41, 48-50)

RESUME, LIVES (3 / 2 / 4 / 5), DIFFICULTY (normal / easy / hard / very easy), CONTINUE, DEMO SOUNDS - the board's DIP
switches (port 04h: MAME's default FFBFh with the bits MiSTer's `.mra` flips; the game reads them when a game
starts) -, INFINITE LIVES, INVULNERABLE, MAXIMUM POWER (MiSTer's cheats: a byte each, poked at each of the program's
frames, only in a game a player started - 0xE229D is 1 and the ship's launch, 9, was seen; never before the RAM test
is done: MD+FX docs/41, 48, 50), AUTOFIRE, CREDITS. Up / down to choose, left / right or A / C to change, B or RESUME
back.

While it is open the master waits in its frame hook: the program stands, the picture stands (the slave has nothing
new), the music's level is down and the effects off (`snd.c`: two internal commands, FEh / FFh). It is drawn by VDP1
after the game's own list (its end mark found and put back): a box and 8 x 8 characters of a 5 x 7 font of our own,
in VDP1 VRAM after the sprite cells (0x70000), in colour RAM banks 61-63 (white, yellow, grey; the next picture puts
the game's colours back). Its code and font are in the cart (`.cold.menu`): RAM-H has no room left (below).

## 3. The save (`save.c`)

The high scores as MAME's hiscore plugin keeps them (0xE221E, 0x38 bytes; 0xE2256, 3 bytes - MD+FX docs/11) and the
menu's options, 72 bytes, file `RTYPELEO_HI` in the Saturn's own backup RAM (Jo Engine's backup: the BIOS's library;
its 24 KB of work space from Jo's heap, now 36 KB).

- At the start the record is read (its sum checked); the options take effect at once.
- Every half second of the program's frames: once the table has been seen not ready (the RAM test) and then ready,
  the saved table is put in; after that a change that stands 3 s is saved. The menu saves when it closes with an
  option changed.
- The save runs on the master (the backup library uses the SMPC, the master's pad read's); a save takes the program a
  moment, once after a new high score.

## 4. In Ymir (`ymir_run`: `YMIR_PAD` - pad 1's keys over frames, `YMIR_SHOT` - pictures at frames, `YMIR_BUP` - the
backup RAM kept in a file; all new)

| Run | What | Result |
|---|---|---|
| save 1 (`-DSAVE_TEST`: a top score 09 99 99 put in once) | a blank backup RAM | the BIOS formatted it; `RTYPELEO_HI` written (status 0x11) |
| save 2 | the same file | loaded, the table put back, nothing saved again (0x130) |
| menu 1 | a coin, START, then START held, down, right, ... | AREA 1, play; the menu over the paused game; DIFFICULTY and INVULNERABLE changed; RESUME: the game goes on; saved (0x11) |
| menu 2 | the same backup RAM | the options as saved (EASY, INVULNERABLE on) |
| play, the console model | a coin, START, fire held, the stick moved | play to GAME OVER and CONTINUE; 54 effects, the coin tune and Area 1's song started; 3,494 pictures of 4,071 M92 frames in play (86 %), convert 395 k cycles a busy frame (all four layers in use) |

## 5. Memory

RAM-H now ends 6 KB below the master's stack (Jo's heap 36 KB for the backup library). The cart's cold code is
0x1AF110 of the 0x1B0000 before `G.BIN`: 4 KB left. Anything new goes to the cart's data, or something moves.

## 6. Next

1. The console: game V4.
2. The picture in play (86 % of frames in the console model, docs/19's sprites and rows).
3. The 13 % over budget of the busiest frames (docs/13).
