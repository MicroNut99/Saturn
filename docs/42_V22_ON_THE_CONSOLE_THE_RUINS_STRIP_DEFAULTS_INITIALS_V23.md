# 42 - V22 on the console: the ruins' hitch (the map's strip every 64 pixels), the defaults, the initials' keys; V23

6 Dec 2026. The owner, V22 on the console (capture `19-45-23`, area 5 played with INVULNERABLE on):

- "the ruins are still glitchy"
- "By default: 5 lives, Continue On, Autofire On"
- "When entering initials the A, B and C buttons select the character. The Start Button finishes the Initial entry.
  Up on the D pad is the same as Pressing Right and Down on the Dpad is the same as Pressing left."

V23 has not been on the console.

## 1. What the capture shows

- **INVULNERABLE by the game's switch (docs/41) on the console: no purple shots at the top, the 1P score counts
  (569,300 -> 650,100) and HI with it, the ship in its own colours.** The boss's purple flashes at the end are its own
  hit flash.
- The ruins: 41-50 new pictures a second in the area's first ten seconds and again later (`fps.py`: mean 52.7 over
  150 s, least 40; 57-60 in between). Frame by frame at 0:12: one picture four frames, then pictures of two.

## 2. One cause found: the map's strip

The model, the ruins' demo (`-DSLOWLOG`): **every 64 frames a picture of 450-580 k cycles - "rows 90 whole, entries
3,691, changed 86"**. Every 64 pixels of scroll the game writes the map's next strip; the count of writes of every
row moves (`gm_vgen`, docs/27), and all three layers were gone through whole for 86 names. 1.0-1.3 frames in the
model, by the usual ratio 2-3 on the console, once a second.

V23: a count for each 8 entries of a row as well (`gm_vblk[2048]`, bytes; raised before the row's count, by all three
writers - shgen's `vbump`, `V33_VBUMP`, `v33c_wb`). satconv (`in->vblk`): a row whose count moved by under 200 with
the same map, and its left edge within 8 columns: only the columns of the blocks whose count moved, and those the
scroll brought in, as a list; only their bytes read fresh. `-DSC_BLK_CHECK` (the columns left out compared, the
attract mode with the ruins' demo): `vbad` 0.

Model, the ruins' demo: rows gone through whole at those pictures 90 -> 0, entries 3,691 -> ~240; the pictures
450-580 k -> 400-440 k cycles. **Less than hoped: about 1,100 cycles a row are left before a row's entries are
reached, and what they are is not found** (timers in the row: `-DSC_DBGB`; the list and the reads past the cache do
not add up to it). Each of the ~90 names changed costs about 1,300 there. So: the hitch is shorter in V23, not gone;
on the console perhaps two frames where it was three or four. Not measured there.

**Not looked at: whether the game itself is slow in the ruins on the console** (the room at 88 %, docs/39). The
CREDITS page opened in the ruins says it: `SPEED nn LOW nn`, `FB`.

## 3. The defaults

`menu.c gm_opt[]`: with no saved record the game starts with 5 lives, CONTINUE on, AUTOFIRE on. A console that has a
record keeps its own.

**Open: with 5 lives a `late.sh` run counts 93,295 instructions on the core (8,618 with 3)** - code the plays, all
with 3 lives, never ran. 57.0 game frames a second in the model all the same; on the console the core is slower. The
owner's console has had 5 lives saved for some time. Next: `-DGM_FBLOG` for the places, a MAME trace with that DIP.

## 4. The initials

The game's state 5 (E229D) is ENTER YOUR NAME. MAME: right and left go through the letters, button 1 takes one,
three and a pilot is done; up, down and button 2 do nothing; 1 Player Start takes a letter too.

V23, in state 5 (`menu.c gm_pad_frame`), both pads: A, B or C a four-frame press of button 1 (no autofire, no start,
no force); up with right, down with left; a tap of START presses button 1 six times, 12 frames apart, until the state
is left; no coin. START held: the menu, as ever. **Not run in the emulator** (no play there reaches a high score by
itself); the code is short, the console will say.

With the table as shipped a lone player who is 1st also sees PILOT 2 only if the second side's score ranks: on V18-V21
that was the hidden ship's (docs/41).

## 5. V23

Kit `work_claude\game_v23` (`GM_VER` 23, coverage `game2k`). Model: the attract mode through the ruins' demo 57.7
game frames a second, no span under 50; `late.sh` 57.0, three spans at 48-49.
