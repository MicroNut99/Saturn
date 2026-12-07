# 47 - Music in the demos, the music player, the initials; V28

7 Dec 2026. The owner: "music should also play with the demo sound ... If you have to rewrite lots of code then cancel
the request"; "Add a simple CDDA audio player just for the build in music to the options menu"; "The ABC entry for
initials letter selection at the end is still broken. The ABC buttons should make a selections and not end the letter
selection process. The Start button ends the initial letter selection only."

## 1. Music in the demos

MAME, 24,000 frames of the attract mode, DEMO SOUNDS on (MAME's default, bit 6 of the DIP word clear): **the board
sends no song in its demos** - only effects, and 20h (stop) at each demo's end. A demo is state 1 (E229D) for 2,495
frames with the area byte (E21D7) 1-5 in turn (Areas 2-6).

In a player's game (MAME, `play_end.lua` with a tap on the sound port) the song comes at each area's start: area byte
0 -> 01h, 1 -> 02h, 2 -> 03h, 3 -> 04h, 4 -> 09h, 5 -> 0Ah (05h the bosses, 0Bh the ending).

Done (`menu.c gm_pad_frame`, a few lines): with DEMO SOUNDS on, while a demo plays (state 1, no player's game) the
area's song is sent as the game would send it in play; asked again if `snd.c` is not playing it half a second on
(`gm_snd_cur`, new: the song playing). The game's own 20h ends it with the demo. DEMO SOUNDS off: no song, as before.

Ymir, 12,000 frames: 02h at demo 1's start, 20h at its end, 03h, 20h, 04h - one each.

## 2. The music player

Options, **MUSIC PLAYER** (above CREDITS): left / right a track (the disc's 02-11, the line below gives its title -
the owner's soundtrack's names, R-Type Leo 32X MD+FX docs/03), A / C / START plays it, the same again stops it. The
game stays paused; the effects stay off. On leaving the menu the game's song starts again from its beginning (a song
that plays once - the start's jingle, the ending - is not started again). `snd.c`: E0h + n plays `songs[n]`, EFh
stops, FFh (the menu left) puts the game's song back if the player played. The rows 11 lines apart now (12 rows).

Ymir (`YMIR_PAD`: the menu at 4,000, two tracks played, one stopped, played again, B): FE E1 E2 EF E2 FF in the log,
then the area's song again.

## 3. The initials

MAME (`play_over.lua` with the lives held to frame 40,000 - 438,400 points - then a game over; the pad by script, a
byte log a frame): state 5 is first GAME OVER being written (E3822 = 50h, ~240 frames), then ENTER YOUR NAME (E3822
= 60h). **E3899 is pilot 1's letters taken; the third ends the entry** - the board's rule (the table's names of five
are its own defaults). Button 1 and 1 Player Start take a letter, right / left go through them. E38A8 counts the frames
since the entry's last input.

V23-V27 passed every press of A / B / C as button 1 from the first frame of state 5: the fire still pressed as the
ship died, or a press while GAME OVER was written, took letters, and the third A ended the entry.

Done (`menu.c`, state 5, pad 1): A / B / C take a letter only on the entry (E3822 = 60h) and only the first two; START
(a tap) takes the rest, one every 12 frames, until three are taken. Pad 2 as before (its letters' byte not found).
**Not run in the emulator** (no play in Ymir reaches the table by itself).

## 4. The capture `2026-12-07_13-29-50.mp4` (Inside of Ruins)

The diags' second line has `N Q V K`: the V27 build. New pictures a second (`tools/vid/fps.py`): 55-60 through most of
the area; **0:47-1:01 49-56** - the stone platforms with the blue lights, the same stretch as 12-10-12's 0:44-0:59.

| 13-29-50 (V27) | P | L | S | U | B | Z | N | Q |
|---|---|---|---|---|---|---|---|---|
| 0:30 | 60 | 104 | 41 | 21 | 244 | 1 | 29 | 5 |
| 0:47-1:01 | 51-55 | 168-236 | 53-75 | 30-37 | 145-196 | 12-23 | 81-134 | 13-21 |
| 1:10 | 60 | 82 | 56 | 18 | 252 | 0 | 8 | 2 |

Against V26 there (12-10-12): **U 41-53 -> 30-37, Z 28-45 -> 12-23** (the palette by pieces). G is 60 throughout: the
game runs at full speed, pictures are lost. Left: the layers, L 170-236 k, with 80-134 names made a picture.

The model, the same stretch (`fullpad` to 44,000, `YMIR_PROF_SLAVE=1 YMIR_PROF_CYC=1`, Ymir frames 43,400-44,000, V28's
source): layers 131 k a picture; NBG1 84.5 entries changed a picture (1.2 new tile cells), 195 gone through. By
function, cycles a frame: `layer()` 53 k (picking the rows 8 k; the changed blocks' counts and columns ~12 k), `row_chg`
37 k (~430 cycles an entry, flat - no line over 18 %: the old cell's look-up 17 %, the new one's 11 %), `row_scan` 20 k
(the entries compared, 88 % on the compare's line), `gm_name_put` 8.5 k. Not changed in V28: no part of it is large
alone - the next step is fewer instructions an entry changed (a short way through `row_chg` for a name that goes
between tiles already in cells), and the row picking by mask.

## 5. V28

Kit `work_claude\game_v28` (`GM_VER` 28, coverage `game2k`, pack `gamecd10`; `build\game.iso` md5 `3cca479f...`):
sections 1-3. Model: attract mode 12,000 frames (56.3 game frames a second), vbad 0, no picture short of a cell.
**What it will not do:** Area 5's platforms stretch is as V27 (section 4).
