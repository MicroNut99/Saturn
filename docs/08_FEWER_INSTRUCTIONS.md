# 08 - fewer SH-2 instructions, and timing build V2 (3 Dec 2026)

While the console's numbers for V1 (docs/07) are awaited, three changes to the translated code were measured on the
simulator.

The method is as in docs/04: the worst frame, the checker's count taken off. Every change was checked first: all 13
windows equal to the blocks at every interrupt, and the SH-2 build equal to the PC.

| | worst frame (sim) | |
|---|---|---|
| docs/04 (with `--funcs-only`, docs/05's switch) | 340,000 | |
| **page F is plain memory** | 314,600 | -7.5 % |
| **a function's entry loads only the flags it needs** | 305,200 | -3 % |
| small subroutines copied into their callers (`--inline`) | 300,700 | -1.5 %, code +230 KB: **off** |

## 1. Page F is plain memory

`rt.h`: a byte or word write anywhere in 0xC0000-0xFFFEF goes straight to memory.
- Before, only 0xD0000-0xEFFFF did. Page F (sprite RAM, palette, the video registers at 0xF8000-0xF9FFF) went through
  a function call for every byte. The sprite list builder (F_34285, 15 % of a busy frame) writes there.
- The checker's bus already treats all of 0xC0000-0xFFFEF as plain memory, so this matches MAME.
- The picture (step 3) will read sprite RAM, palette and registers from the V33's memory at the end of a frame
  instead of catching each write.

## 2. A function's entry loads only the flags it needs

Before, a function loaded every flag it touches from the global struct on entry, because its resume path (the
dispatcher entering it at any block) can need them.
- Now the resume path loads everything, and the normal entry loads only the flags that are read before they are
  written, or stored somewhere (a call, a return, an exit) on a path where nothing wrote them first. This takes a
  must-write analysis over the function's blocks (`xlat.py`, `needl`).
- A call that comes back somewhere unexpected now exits without storing flags (`V33_EXIT_NF`). The flags there are the
  callee's, already in the global struct. Before, a stale copy could overwrite them.

## 3. Small subroutines copied into their callers (tried, off)

`xlat.py --inline` copies a subroutine of up to 12 blocks and 48 instructions, which calls nothing and leaves only by
its return, into each caller. Its return checks the address and jumps to the instruction after the call.
- 107 subroutines, 905 call sites. It saves 1.5 % and adds 230 KB of code, so it is off.
- With 20 instructions it saves nothing.

What a call costs is now mostly the large callers' own entry and exit (saving and restoring registers), not the small
callees.

## 4. Timing build V2

The same disc as V1 with this code: `S:\!\Saturn\work_claude\timing_v2\` (`game.bin` md5 `d4e1c72a...`).

In Ymir, the first window takes 501,216 cycles (V1: 555,776), and all 12 are OK.

Running V1 and V2 on the console shows how much of the gain is real.

## 5. The console's first run (V2, the owner's photo, 3 Dec 22:11)

**Every window said NO FILE, and the screen's last line read "NO 4 MB RAM CART (ID ff)".**
- The cart did not answer: its ID byte (0x24FFFFFF) read 0xFF after the same set-up libyaul's `dram_cart_init` does.
  A Sega 4 MB cart reads 0x5C.
- With no cart RAM, the windows (loaded into the cart) could not be read back, so all of them failed. No timing came
  out.

**Timing build V3** (`work_claude\timing_v3\`, `game.bin` md5 `5f47c5c4...`):
- It shows the cart's ID read before and after the enable write, and a write / read test at four places in its 4 MB.
- It stops if the test fails.
- Ymir with the cart: "CART ID 5c / 5c, RAM TEST 4 OF 4", all 12 windows OK.
