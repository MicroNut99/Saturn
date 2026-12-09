# 58 - The name entry fixed; the SAROO credit; V40

9 Dec 2026. The owner, on V39:
- "when entering initials only the first letter can be entered. After that A, B and C all exit";
- "Add this to the Credits after the line: Ported By MicroNut99 - SAROO fix by @yzbyu76, Analog MemoriesTV and
  Giufa_Online. You'll have to make room. I dont think the diags there help much any more."

## 1. Why the entry was wrong

docs/47 read the entry from one MAME run: "E3822 = 60h is the entry, E3899 the letters taken, the third ends it". All
three were wrong:

- **E3822 and E3899 are fields of an object record, in whichever slot the game gave the entry.** In MAME's run the
  entry's record was at E3870, so its letter count fell at E3899. In Ymir's run of V39 (a game over with a table
  score), the same record was at E4E00. Its bytes match MAME's from +20h on: `03 00 3f ... 50 14 00 14 00 20`.
  E3822 never became 60h there.
  - So V28-V39 mostly never let A, B or C through: the "is it the entry?" test read a byte of some other object.
  - When it did, it stopped A, B and C after two letters, because the count it read was not the entry's.
- **The entry takes five letters, not three.** MAME (`tools/game/plays/play_entry.lua`): button 1 pressed for 4
  frames every 90 frames takes one letter a press, and the fifth ends the entry. The BEST PILOTS names are five
  characters: KOUTA, SAKOS, HIRO + a space.
- **The characters:** A-Z, two marks (5Bh, 5Ch in the name), then **RUB**, **END**, **SPACE**, then back to A. RUB, END
  and SPACE all read as 00h in the name buffer. Found in Ymir by stepping left from A and taking each one:
  - one step left of A is SPACE (a blank is taken);
  - two steps is END (the entry ends at once);
  - three steps is RUB (the last letter is taken back).

  The name being made is at E2305 (letters, then the cursor's character), a fixed address. The record's +29h is the
  letters taken and +3Eh is the cursor (A = 1 ... END = 30).

## 2. V40's entry (`menu.c`, state 5)

- **A / B / C:** one letter per press (button 1 for 4 frames), up to five, on either pad.
- **START (a tap):** walks the cursor to END the short way and takes it. The entry ends with the letters taken so far
  (V20-V39 had START press button 1 again and again, which filled the name with copies of the cursor's letter). The
  record is found by its fixed bytes (`03 .. 3f` at +22h, `50 14 . 14 . 20` at +2Ah), scanning page E in 16-byte
  steps. If it is not found, START takes the remaining letters as before.
- **Nothing in state 5's first 360 frames**: GAME OVER is written and ENTER YOUR NAME typed out. A press held from
  play, or made while the text is still coming, no longer takes a letter.
- Up = right and down = left, as before.

Ymir (V40; the score poked to 438,400 at E2259, lives to 1 at E229A; `ymir_run`'s new `YMIR_POKE` and `YMIR_WATCH`):
1. A takes A; right; B takes B.
2. START walks left B -> A -> SPACE -> END and takes END.
3. BEST PILOTS: 1ST 438500 AB.

A first form of V40, with START pressing button 1 for the rest, gave ABCCC (copies of the cursor's letter); that is why START now goes to END.

## 3. The CREDITS page

- Added after PORTED BY MICRONUT99: **SAROO FIX BY @YZBYU76, / ANALOG MEMORIESTV AND / GIUFA_ONLINE**.
- The run's figures (PIC, SND, PG, F/P/V/Y, FB/L/S, SPEED, M, CART) are gone, and so is the memory check the page ran
  when it opened.
- A line VERSION 40 is added.
- The menu font gains `@`, `_` and `,`.

The stop report's two pages keep their figures.

`GM_VER` 40. Kit `work_claude\game_v40`. Not on the console yet.
