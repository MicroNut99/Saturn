# 59 - The music player; the credits' wording; V41

9 Dec 2026. The owner, on V40:
1. "The music player broke. It wont play the first or second track and the plays the wrong tracks for other
   positions."
2. On the CREDITS page: "change this: translated to the SH-2 by Fable".
3. "Remove Music: Soundtrack and FX: MAME".

## 1. The music player

- **Neither the player nor the sound code has changed since V30.** `snd.c` is V30's byte for byte, and the player's
  part of `menu.c` too. The disc's track layout is V30's (the same ten tracks, track 2 five frames later because the
  data track is longer).
- **In Ymir every position plays its own track**, in V40 and in V41. The disc was built with ten test tones (track n
  at 110 x n Hz, `TRACKS=`). Each position 02-11 was played in turn from the menu, each while the one before was still
  playing, and the tone was read from `YMIR_WAV`: 220, 330 ... 1210 Hz, all right.
- **So the fault is the console's.** The likeliest cause, not proven: the player asks for a new track while the last
  one is still playing. Tracks 2, 5-7, 9 and 10 go through Jo's play-by-track. Tracks 3, 4, 8 and 11 stop the drive
  first and play by address. A drive that does not take a play request while it is busy gives no track, or gives the
  one asked for before - the owner's two symptoms.
  - In play this does not come up: the game stops one song (command 20h) before it starts the next.

V41 (`snd.c`, the player's E0h + n only):
- the drive is stopped first;
- the track is asked for 8 blanks later;
- after 1.5 s, if the drive is not playing it, it is asked for once more.

The game's own songs are unchanged.

## 2. The CREDITS page

- "THE SATURN SH-2" now reads "THE SH-2 BY FABLE".
- The MUSIC / FX line is gone.
- VERSION moves up into its place.

`GM_VER` 41. Kit `work_claude\game_v41`. Not on the console yet; what to listen for there: each position's own track,
straight away.

## 3. V42: the SAROO credit's four names

The owner (15:20): "SAROO fix by @yzbyu76, Analog Memories TV, Giufa_Online and TrekkiesUnite118". The page now reads,
under PORTED BY MICRONUT99, in four lines: SAROO FIX BY @YZBYU76, / ANALOG MEMORIES TV, / GIUFA_ONLINE AND /
TREKKIESUNITE118. VERSION moves down a line. Nothing else changed; `GM_VER` 42. Kit `work_claude\game_v42`.
