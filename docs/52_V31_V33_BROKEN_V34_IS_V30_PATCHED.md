# 52 - V31-V33 broken; V34 = V30 with the SAROO timing, patched in

8 Dec 2026. The owner: "R-Type Leo will only boot using my 20-pin Fenrir ODE / will not start using my 21-pin Fenrir ODE
/ will not start using the Saroo ODE cart"; "v32 is totally broken ... it doesnt work on either 20 or 21".

## 1. What broke

**V31's load** (docs/50: COLD.BIN and G.BIN copied into the cart by the CPU, read back, the whole load given up if a
64 KB chunk still differed after 3 writes) fails on the owner's consoles - the 4:55 clip, `NO COLD.BIN, OR TOO BIG`.
V30 loaded the cart by DMA, checked it against SUMS.BIN, carried on with `MEMORY BAD: n BLOCKS` and let pg.c repair
pieces from the disc. V31, V32 and V33 all have the new load: **all three are withdrawn.** Why the CPU's copy fails
there and not in Ymir is not known.

## 2. The 21-pin console (video `2026-12-08_16-06-15.mp4`, V30)

- Launched from the Fenrir's menu: the Fenrir's own loader (`LOADING`, a bouncing disc - its DirectBoot, which skips
  the BIOS) stays there; reset by the owner after ~20 s.
- After the reset the console boots the cart in its slot (Pseudo Saturn Kai Lite V6.411a), which boots the same disc
  through the BIOS (`Detected real saturn disc`, the 443 KB first file read): **V30 loads and plays** - `MEMORY BAD: 5
  BLOCKS, FIRST 24A0000`, RAM TEST OK, ROM TEST OK, the title.

So the game runs on that console; the Fenrir's DirectBoot does not start it. Not found: what DirectBoot does
differently (its source is not public; retrorgb's note: "a few games have issues with direct-boot", with the BIOS boot
as the other choice). The Fenrir's launch choice that boots through the BIOS is the way there.

## 3. V34

The build workspace (the coverage, the packs, the hot lists, Jo Engine's build) went with the old container, so V34 is
**V30's own disc with bytes changed** - `tools/patch/v34_saroo.py <V30 game.iso> <out>`, each byte checked before it is
changed:
- **SAROO's timing (docs/51):** jo_main's write of ASR0 = 0x23301FF0 becomes a call to a short routine in the place of
  the loading screen's SOUND CLOCK WRONG warning (that warning is gone: shown only when the sound clock was off). It
  skips the write when the BIOS's backup library pointer (0x06000358) is SAROO's (0x02xxxxxx) **and** SAROO answers
  "SR" at 0x25807000; on any other console no CS2 read is made and the write is V30's. AREF = 0x13 as before.
- SCREEN DIAGS off by default (V32's change: gm_opt[6] at 0x06072D2A).
- The version on the stop report and CREDITS: V34.
- Everything else is V30, the load included.

Ymir (the owner's US BIOS 1.01a, `--cart`, 3,600 frames): V30, V34, and two test forms (the SAROO branch taken: the CS2
read made; and the write skipped) all give the same picture at frame 3,600 - the demo's GAME OVER; V34's without the
figures. Ymir is not SAROO and has no A-bus timing. Kit `work_claude\game_v34` (`build\game.iso` md5 `102ad6a6...`).

**What it will not do / not known:** SAROO is not checked (the save's crash in V30 had the same cause, docs/51 - not
proven). The 21-pin Fenrir's DirectBoot is as V30.
