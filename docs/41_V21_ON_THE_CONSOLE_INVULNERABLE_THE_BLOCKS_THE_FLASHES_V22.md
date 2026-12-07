# 41 - V21 on the console: INVULNERABLE by the game's own switch, the shaking blocks, the flashes before the title; V22

6 Dec 2026. The owner, V21 on the console (captures `17-59-01`, `18-10-58`, `18-13-36`, and V18's `12-24-15` at 2:25-2:40):

- "The start of video show what I meant by a new bug. This level didnt glitch in the past."
- "there is an annoying set of flashes at the end of the demo and the start of the next title screen. Can that be
  removed or supressed somehow?"
- "It looks Like player 2 had been starting off screen. You can see player2 shots as purple at the top of the screen
  in the last 5 videos. When the game ends and asks to enter Initials its looking for a 2 player entry ... It only
  happens with Invulerablity on."
- "stop poking the ship's state. Find the place in the game's code where a hit on the player is decided and skip
  that<<<< Do this. Then the ship wont go thru the white flash code either."

Nothing of V22 has been on the console.

## 1. The purple shots: missed in every capture since V18

They are there: `18-13-36` at 0:12-0:17 - purple crescents along the picture's first lines, the ship mid-screen; V18's
`12-24-15` at 2:25-2:40 - the same, the 1P score standing at 179300 while HI goes 284500 -> 288500, the 2P side
"INSERT COIN / GAME OVER". **The captures were read with `odd.py`, `fps.py` and against MAME's attract frames:
stalls, single frames, speed. None of them looks at what is in a played picture. The owner's words about a capture
come first; the tools after.**

## 2. INVULNERABLE

Up to V21 it was MiSTer's cheat for the game (`menu.c`): each frame 60h into E286A and 80h into E27FD. What those are
(MAME: taps on both, the code read with the debugger's `dasm`; the player's record is at E27F0, `bp`):

- E286A (`[bp+7Ah]`, a word): the frames left of the state a new ship is in (0000:0BCD: no hit tests, the white
  flash), counted down at 0BFC. Held at 60h: **the ship never leaves that state.**
- E27FD: the high byte of the ship's flags (`[bp+0Ch]`; bit 15 set at 0B15, cleared at 0C0F as that state ends).
  80h written over it: **the other seven bits cleared each frame.**

In MAME both pokes together: the 1P score never counts. The second ship above the screen was not reproduced in MAME
(area 1 to its boss, each poke and both; the long runs without MAXIMUM POWER). **What makes it on the console is not
found**; the owner: only with INVULNERABLE on.

**The game has its own switch.** The ordinary state (0000:0C1E) calls the hit tests (13D8, 4E08, 3000:4885,
3000:4A0B); a hit goes to 0C65:

    0C65  cmp byte ss:[226Ah],1 / be 0C77
    0C6D  test word ss:[0],80h  / be 0C77
    0C76  ret                           ; not killed
    0C77  ...the ship is lost

**Bit 7 of the word at E0000.** MAME, that bit set from frame 1,200 and nothing else: 10,000 frames, no ship lost
(without it all three by frame 3,000), the score 72,900, the weapons picked up, no flash.

V22 (`menu.c gm_cheats`): the bit set in a player's game with INVULNERABLE on, cleared otherwise (the demos must die
as recorded). No poke of the ship. `0000:0C76` and four more instructions were in no play: traced
(`play_odd.lua ODD_INV=1`, one and two players), coverage **`rtwork/sat/game2k`** (35,642 instructions, 44,028 ways).
In Ymir (`late.sh`, the three cheats on): 57.2 game frames a second, the score counting (90,900 in area 2), the ship
in its own colours.

## 3. Area 2's demo: the blocks shaking (V21's own fault)

`17-59-01` frame by frame from 0:20: the stone blocks (sprites) move in frames where the ground (the layers) does
not. docs/40's `gm_yield` made a sprite picture when a layers' pass was a frame and a half old, or most of a frame
and still at NBG0 / NBG1. In the model area 2's pictures take under a frame; on the console about two (33 a second,
docs/39) - so there every second picture had its sprites a frame ahead. docs/40 named this danger and set the line by
the model's times. **V22: only a pass over three and a half frames old (`GM_YIELD_T` 12,300 timer counts)**: a whole
screen's names, not a slow scene. The volcano's stall in the model: 2 sprite pictures in its 6 frames (V21: 5); on
the console's 8-12 frames more.

## 4. The flashes between BEST PILOTS and the title

MAME's frame 3836: 44 colours change at once - colour 0 (the backdrop) to grey 4631h and the title's colours - a
frame before the title's black layer is up: **one grey frame with the BEST PILOTS text on it, on the board too.** The
console shows it and a second one 9 frames later (the layers come a picture after the colours).

V22 (`main.c pal_apply`, `back_tick`): when the backdrop's colour leaves black and under 16 colours are lit (a screen
faded out), the colour RAM and the back colour wait 20 blanks. In Ymir: no bright frame from BEST PILOTS to the title
(V21: one of 110-129 of 255). The title's logo starts its fade 4 frames later than on the board. A scene that brings
a backdrop colour in from a black screen starts a third of a second late with it; none is known.

## 5. V22

Kit `work_claude\game_v22` (`GM_VER` 22, coverage `game2k`, pack `gamecd10`). Model: attract mode 14,000 frames 56.8
game frames a second, no span of 64 blanks under 51; `late.sh` 57.2, one span at 48.

Waiting for the console: INVULNERABLE on through a game - the top of the screen, the 1P score, the initials; area 2's
demo; BEST PILOTS to the title; the volcano demo (the sprites now start later in the stall).
