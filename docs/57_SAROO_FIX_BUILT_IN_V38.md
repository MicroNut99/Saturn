# 57 - SAROO's fix built in; V38

9 Dec 2026. The owner passed on a SAROO user's fix for V30: three lines in the SD card's `SAROO/saroocfg.txt`
(`[R-Type_Leo_SegaSaturn_v30]`, `[ V0.001]`, `M_605DB42=0009`) - "If it can be built into the game then great".

## 1. What the fix is

`M_605DB42=0009` tells SAROO to write 0x0009 (the SH-2's NOP) at 0x0605DB42 once the game is loaded. In V30's program
(`0.BIN`, loaded at 0x06004000) that address is `mov.l r2,@r1` with r2 = 0x23301FF0 and r1 = 0x25FE00B0: the store
of the 4 MB cart's A-bus timing into the SCU's ASR0, at the start of `jo_main`. With it made a NOP, SAROO's own timing
(0x38803880) stays. That is docs/51's finding: the cause, and the cure V33 made, in V33's source.

The address is V30's alone: in any other build the program is laid out differently, and the line would put a NOP over
another instruction.

## 2. V38 = V37 + that, in the source

`main.c jo_main`: SAROO is found by its ID register (0x25807000 reads 0x5253, "SR") and then the ASR0 write is left
out. On any other console the write is made as before. Nothing else of V31-V33 is in it: the cart is loaded as V30
does (the CD into the cart).
`GM_VER` 38.

Ymir (no SAROO there, the write made): boots, the title, coins - as V37. SAROO: not run here; the owner's machine
decides. **With V38 the `saroocfg.txt` lines are not needed and must not be used** (they are for V30's address).

Kit `work_claude\game_v38`.

## 3. V39: SAROO's register read only on SAROO (use V39, not V38)

V38 read SAROO's ID register (0x25807000, on the A-bus's CS2) on every console. V34 had read it only when the BIOS's
backup library pointer (0x06000358) already pointed at SAROO's program (0x02xxxxxx), so that on any other console no
CS2 read is made and the start is V30's to the instruction. V39 does that, too (`main.c`). Nothing else changed;
`GM_VER` 39. V38 was never run; V39 replaces it.

Ymir: boots, the title, two coins = CREDIT 2 (page E is at `_v33_e` = 0x0609AC30 in this build).
Kit `work_claude\game_v39`.

## 4. V39 on the console (the owner, 9 Dec 10:02)

"tested v39 and it still requires c to restart and boot": as expected, since nothing in V38 / V39 touches the Fenrir's
DirectBoot (docs/54: the 21-pin unit's loader never hands over to the disc). Launch choice C (or Z) stays the way on
that unit.
