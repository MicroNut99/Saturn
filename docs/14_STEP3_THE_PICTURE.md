# 14 - step 3 begun: the picture, measured (4 Dec 2026)

Step 3 draws the M92's picture the Saturn's way. Before any of that, this round makes sure the inputs are complete
and the target is exact: MAME's own picture, re-made outside MAME from a capture of the video state.

## 1. The capture (`tools/pic/capture.lua`)

MAME 0.264 with a Lua script, on the same play as step 2's windows. For each window it writes:
- **`start.bin`**: the video state at the window's start:
  - VRAM D0000-DFFFF;
  - sprite RAM and the palette (F8000-F8FFF);
  - the sprite buffer;
  - the playfield and master control ports (0x80-0x9F);
  - the sprite control (F9000-F900F) and the video control (F9800).
- **`writes.bin`**: every video write after that, with the beam's position (line x 512 + x). This MAME's Lua has no
  `vpos`, so the position comes from `time_until_pos(0, 0)`.
- **`frame_<n>.rgb`**: MAME's picture at each frame's end.

The script keeps the sprite buffer itself, as the driver does: a copy of the sprite RAM at each write to F9008.

## 2. MAME's picture re-made (`tools/pic/m92ref.cpp`, `m92state.h`)

m92ref re-implements m92_v.cpp's drawing:
- the three playfields' tilemaps, with scroll, rowscroll, wide maps, and the priority groups' transparency masks;
- the sprites;
- MAME's partial updates: the raster line compared at each line's start, and the lines so far drawn with the state as
  it is then.

Three things had to be found:
- **MAME shows each picture one frame late.** `frame_<n>` is what frame n-1's writes drew. MAME's screen keeps two
  bitmaps.
- **It colours them later.** The picture is in pen numbers, made colours with the palette as it is when frame n ends.
- **The first sprite drawn is in front.** drawgfx's `prio_transpen` always sets bit 31 of the priority mask. A pixel
  a sprite has covered (priority 31) is never drawn again, even when that sprite was itself hidden by a tile.

Result: **all 12 windows x 5 frames, 0 pixels differ** from MAME. Run it with
`m92ref <rom folder> <capture folder> [frames] [out.ppm]`.

## 3. What the game uses (`M92_STATS=1`, the first frames of the 12 windows)

| | |
|---|---|
| PF3 (bottom) | always opaque; never a front pixel |
| PF2 | back pixels; front pixels (priority group 1, pens 8-15) in one window only (33,362) |
| PF1 (top) | mostly front tiles: group 2 (pens 1-15 over sprites) everywhere, group 1 (pens 8-15) and group 0 in some windows, all in the same frame |
| a back pixel of PF1 over a front pixel of a lower layer | **never** |
| a sprite hidden under a back pixel (MAME's priority quirk) | **never** |
| sprites over everything (colour bit 7) | in every window, 240-1,400 pixels |
| rowscroll, wide (1024-pixel) maps | **never** |
| raster splits | 2 or 5 parts a frame: PF1 switches to VRAM base 3 at line 231 (the status bar, with its own scroll); in area 2, PF2's X scroll changes at lines 55, 87 and 119 (the parallax bands) |
| the backdrop | never seen (PF3 covers it) |

## 4. The plan for the Saturn's picture

- **Colours:** VDP2's colour RAM, 2,048 colours. The M92's 1,024 are copied as they are (both xBGR 555).
- **Playfields on VDP2's normal backgrounds, 16-colour cells:**
  - NBG0 = PF1's front;
  - NBG1 = PF1's back;
  - NBG2 = PF2, its front pixels by VDP2's per-dot special priority (colour codes 8-15, priority group 1 only);
  - NBG3 = PF3, colour 0 opaque.

  PF1's front and back come from the same map, with cells changed: a group 1 tile split into its pens 1-7 (back) and
  8-15 (front); group 2 front only; group 0 back only.
- **Priorities:**
  - every background at p;
  - PF2's front dots and NBG0 at p + 1;
  - sprites at p. At equal priority VDP2 puts a sprite over the backgrounds, and NBG0 over NBG1-3.
  - sprites over everything at p + 2.

  The one case this orders wrong (PF1's back over PF2's front) was never seen.
- **Sprites on VDP1:** one command a 16 x 16 cell, 16-colour bank mode. They are sent in the reverse of the M92's
  order: VDP1's last pixel stays, the M92's first does. A hidden sprite still covers the ones after it, as in MAME:
  VDP1 keeps its pixel, and VDP2 hides it behind a front tile.
- **Raster splits** become line scroll tables (X and Y a line). A map holds every VRAM base a frame uses (PF1:
  bases 0 and 3, side by side).
- **Cells are a cache.** The tiles (2 MB) and the sprites (4 MB) do not fit in VRAM. Each frame the slave SH-2:
  - turns the visible map entries into cells it already holds;
  - uploads the missing ones from the area's graphics in RAM;
  - writes VDP1's command list.

## 5. Next

1. The conversion (M92 state -> VRAM images, registers, line tables, VDP1 commands) as portable C. It will run on the
   slave SH-2.
2. On the PC, a model of the VDP1 / VDP2 features used, to draw the conversion's output against m92ref, pixel for
   pixel.
3. Then the same code on the Saturn, in Ymir, against MAME's pictures.
