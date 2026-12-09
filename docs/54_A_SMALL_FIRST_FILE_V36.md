# 54 - A small first file; V36

8 Dec 2026. The owner: "why does our game require a full boot cycle to inialize properly when others do no", and a
pasted list of what a direct boot can leave behind (VDP state, `.bss`, SCU masks, the slave and the sound CPU, the
CD block), with "check where it hangs" by a colour at the start.

## 1. What the list asks, against this program

- Our Jo Engine (the owner's `joengine-master`, v2026, no SGL): `start.S` masks interrupts, sets its own stack, purges
  the cache, clears `.bss` and the engine's work area; `jo_core_init` stops and restarts the slave by the SMPC
  (`DisableSlaveCPU` / `EnableSlaveCPU`, with retries), and the sound CPU (`audio.c`), sets VDP2 and VDP1 itself, and
  opens the CD block (`jo_fs_init`). So most of the list is done already.
- Not known: whether the program starts at all on DirectBoot. In the 16:06 video the Fenrir's LOADING disc keeps
  moving for 20 s and the game's loading picture never comes: either the Fenrir's loader is still running, or it runs
  on the slave while our program is stuck before it touches the screen.
- What makes this disc unlike most: its first file - the whole program, 443 KB loaded at 0x06004000 in one go. A
  loader that keeps itself in the same memory (until it jumps) is overwritten by a file that large. Most discs start
  with a small first file that reads the rest.

## 2. V36

`tools/patch/boot0/` (`build.sh <Jo's LINUX compiler folder>`, `mk_boot0.py <in iso> <out iso> <work>`):
- the first file `0.BIN` is now 612 bytes: `entry.S` (64 bytes, at 0x06004000: masks interrupts, copies the reader to
  the low work RAM at 0x00280000, purges the cache, jumps) + `reader.c` (548 bytes);
- the reader **turns the whole screen dark blue at once** (VDP2's back screen, every layer and the sprites off) - the
  first sign that this disc's code runs; then resets the CD block's selectors and reads `MAIN.BIN` (the program, the
  first file up to V35) from the disc into 0x06004000 by the CD block's commands, purges the cache and jumps to it;
- V35's header (product number), the version 36 (header V0.036, the stop report, CREDITS).

Ymir (US BIOS 1.01a, 6,000 frames): the BIOS's logo, one frame of blue, the loading picture, the title - the same
timeline as V35 to the frame (pictures at 600-4,800 equal). Kit `work_claude\game_v36` (`build\game.iso` md5 `c96439ab...`).

**What it tells / will not do:** on DirectBoot, a blue screen = our code ran and the hang is after it (in the game's
own start); no blue = the Fenrir's loader never handed over. Whether the small first file is the cure: not known.

## 3. V36 on the 21-pin Fenrir's A (the owner's video `2026-12-08_17-20-15.mp4`)

5.4 s of the Fenrir's LOADING, the disc spinning, then still, then spinning: **no blue**. The Fenrir never hands over to
the disc - none of our code runs, so no change to the program can reach this. The same disc starts with A on the
20-pin Fenrir: what differs is that console's setup - its Fenrir (firmware), its console, the Pseudo Saturn Kai cart in
its slot (docs/53: a Fenrir hang at "now loading" cured by taking Pseudo Saturn Kai out of the slot).
