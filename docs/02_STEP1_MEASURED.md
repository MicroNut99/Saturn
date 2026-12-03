# 02 - step 1: what the arcade does each frame, measured in MAME (3 Dec 2026)

## How

MAME 0.264 played the whole game unattended, with the same inputs every run (`tools/m0/play_inputs.lua`):
- a coin and start;
- fire held on and off, the Psy Bit every 10 s;
- the stick swept;
- the cheats poked from frame 1,200 (infinite lives, invulnerable, maximum power), so one run goes through all six areas.

The areas run from frame 704 to 66,642 (the ending). The runs are frame for frame the same: the debugger's cycle
counts agree in all 61,355 frames compared.

| script | what it records |
|---|---|
| `measure.lua` | each frame: the area (RAM 0xE21D7) and the game's state (0xE229D); the CPU's writes to VRAM, palette and sprite RAM. Through the debugger: the cycle count when the main loop starts (30794h) and when it waits (30787h) |
| `measure2.lua` | each frame: the tiles each layer shows (from its page, width and scroll); the sprites on screen; every write to the video ports (80h-9Fh) with the line it lands on |
| `trace.lua` | the main CPU's instructions in twelve 3-frame windows, two per area (a typical frame and the area's busiest) |
| `report.py` | the tables below |

The main loop runs once a frame. It ends with `inc ss:[32h]` and waits at 3078Ch until the frame interrupt has counted
it on.

## 1. The CPU's time (the V33 has 150,000 cycles a frame)

| area | main loop busy: mean | median | 99th % | max |
|---|---|---|---|---|
| 1 | 47,603 (32 %) | 45,959 | 97,365 | 117,360 in play (806,307 once: the area's set-up) |
| 2 | 62,988 (42 %) | 60,920 | 103,277 | 128,675 (86 %) |
| 3 | 66,777 (45 %) | 61,740 | 125,854 | 158,061 (105 %) |
| 4 | 68,435 (46 %) | 61,714 | 127,717 | 152,995 (102 %) |
| 5 | 67,901 (45 %) | 67,443 | 103,975 | 133,435 (89 %) |
| 6 (final) | 72,492 (48 %) | 71,134 | 122,471 | 156,519 (104 %) |

The arcade itself runs out of time now and then (over 100 %): those frames take two.

Instructions a frame, counted in the trace windows (the wait loop left out, interrupts in):

| | area 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| a typical frame | 7,777 | 24,888 | 11,229 | 11,580 | 19,826 | 12,039 |
| the area's busiest | 21,418 | 22,102 | 26,964 | 25,743 | 20,725 | 21,958 |

The twelve windows ran 8,392 different instruction addresses.

**For the Saturn:** at most about 27,000 V33 instructions a frame. The master SH-2 has about 477,000 cycles a frame.
Gate of Thunder's translated HuC6280 code took 6.4-7.2 SH-2 instructions per instruction. At 6-8 here, the worst
frame is 160,000-220,000 SH-2 instructions, a third to a half of one SH-2. **That ratio is an estimate; step 2
measures it.** The slave SH-2 is left for the picture.

## 2. The picture

| area | layers on | distinct bg tiles on screen: mean / 99th % / max | sprites on screen | distinct sprite tiles (16x16) on screen |
|---|---|---|---|---|
| 1 | 3 | 445 / 909 / 920 | 46 / 158 / 170 | 74 / 157 / 251 |
| 2 | 3 | 538 / 691 / 697 | 53 / 107 / 168 | 75 / 151 / 178 |
| 3 | 3 | 863 / 981 / 985 | 63 / 122 / 160 | 116 / 250 / 331 |
| 4 | 3 | 977 / 1,625 / 1,651 | 53 / 107 / 115 | 69 / 138 / 199 |
| 5 | 3 | 547 / 965 / 983 | 68 / 117 / 123 | 106 / 282 / 406 |
| 6 | 3 | 209 / 437 / 449 | 66 / 157 / 192 | 117 / 307 / 531 |

Seen in each whole area (on screen at least once), in this play:

| area | frames | distinct bg tiles (32 bytes each) | distinct sprite tiles (128 bytes each) | together |
|---|---|---|---|---|
| 1 | 11,678 | 2,931 (94 KB) | 3,030 (388 KB) | 482 KB |
| 2 | 7,783 | 1,597 (51 KB) | 2,002 (256 KB) | 307 KB |
| 3 | 8,473 | 1,643 (53 KB) | 2,857 (366 KB) | 419 KB |
| 4 | 9,198 | 3,859 (123 KB) | 2,869 (367 KB) | 490 KB |
| 5 | 9,939 | 4,781 (153 KB) | 4,265 (546 KB) | 699 KB |
| 6 | 14,884 | 1,187 (38 KB) | 7,403 (948 KB) | 986 KB |

The CPU's writes a frame (mean / 99th % / max):

| area | VRAM words | palette words | sprite RAM words |
|---|---|---|---|
| 1 | 153 / 458 / 28,416 (the area's start) | 44 / 80 / 2,048 | 131 / 513 / 1,076 |
| 2 | 150 / 458 / 970 | 35 / 64 / 400 | 158 / 344 / 596 |
| 3 | 148 / 522 / 582 | 64 / 192 / 576 | 191 / 415 / 546 |
| 4 | 148 / 522 / 1,386 | 38 / 80 / 512 | 180 / 404 / 448 |
| 5 | 306 / 1,002 / 2,762 | 71 / 128 / 544 | 206 / 348 / 396 |
| 6 | 149 / 458 / 1,610 | 120 / 160 / 736 | 213 / 462 / 540 |

Video port writes inside the picture (raster splits):
- **Every area: line 231.** Layer 1 changes its page and scroll for the status bar at the bottom.
- **Area 2 also has lines 55, 87 and 119**, in 7,142 of its 7,783 frames. Layer 2's X scroll changes there (parallax
  bands); its Y scroll and page stay.
- The per-line scroll from VRAM (row scroll) is never on.

**For the Saturn:**
- **Layers:**
  - Three game layers plus the status bar fit VDP2's four tile planes.
  - Area 2's bands are X scroll only: VDP2's line scroll table on NBG0 or NBG1 does them exactly.
  - The status bar is a plane of its own from line 231 (a window).
- **Memory:**
  - An area's tiles and sprite tiles are at most about 1 MB (area 6, mostly sprites). The 4 MB cart holds a whole
    area, loaded from the CD at its start.
  - A whole area's bg tiles (153 KB at most) fit VDP2's 512 KB VRAM at once.
  - On screen in one frame: at most 1,651 bg tiles (53 KB) and 531 sprite tiles (68 KB). VDP1's VRAM keeps the area's
    sprite tiles that are in use, copied in from the cart as they appear.
  - How many new sprite tiles appear in a frame is not measured yet (step 3). The cart's bus is slower than work RAM.
- **Palette:** 2,048 colours = VDP2's colour RAM in mode 1. The CPU writes 35-120 palette words a frame (2,048 in a
  fade).

## 3. Verdict

From these numbers the Saturn can keep up:
- the program on one SH-2, with room (if the 6-8 ratio holds);
- the picture's work on the other;
- the layers and splits map onto VDP2;
- an area's graphics fit the 4 MB cart.

What decides it in step 2 is the translated code's SH-2 cost per V33 instruction. The measurements are of one play with
the cheats on; another path through an area can show some tiles this one did not.

## Not measured yet

- Sprite and layer priorities: how the arcade's priority bits map onto VDP1/VDP2's (step 3).
- New tiles a frame (the cart-to-VRAM copies).
- The sound: the music becomes CD audio, the effects PCM, as on R-Type Leo 32X.
