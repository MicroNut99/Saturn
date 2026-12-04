# 15 - the picture drawn the Saturn's way, on the PC (4 Dec 2026)

docs/14's plan, written and checked. **`tools/pic/satconv.c`** turns a frame of the M92's video state into what VDP1
and VDP2 draw. It is plain C, for the slave SH-2. **`m92ref M92_SAT=1`** draws its output with a model of the VDP
features it uses and compares the result with MAME's picture (m92ref's, itself equal to MAME's).

## 1. What satconv makes

- **Colour RAM:** the M92's 1,024 colours. The back screen is colour 0, the M92's backdrop.
- **NBG0-3, 16-colour 8 x 8 cells, 2-word names, one 64 x 64 map per VRAM base a layer shows in the frame (up to two):**

  | | shows | its cells | priority |
  |---|---|---|---|
  | NBG0 | PF1's back | group 0 the tile, group 1 its pens 1-7, group 2 none | 2 |
  | NBG1 | PF2 | the tile; group 1 names carry the special priority bit | 2; with VDP2's per-dot special priority, a marked tile's pens 8-15 at 3 |
  | NBG2 | PF1's front | group 1 its pens 8-15, group 2 the tile, group 0 none | 4 |
  | NBG3 | PF3 | the tile, colour 0 drawn (opaque) | 2 |

  At equal priority VDP2 shows the sprite, then NBG0, NBG1, NBG2, NBG3. So:
  - sprites (2) are over every back pixel;
  - PF1's back is over PF2, and PF2 over PF3;
  - PF2's front (3) and PF1's front (4) are over the sprites.

  Sprites over everything get 5.
- **Each layer's lines:** on or off, which map, the map's pixel at the line's left edge (X and Y). This is how a
  raster split shows: PF1's status bar (VRAM base 3 from line 231) and PF2's parallax bands. On the Saturn, NBG0 and
  NBG1 do this with line scroll tables. NBG2 and NBG3 have none, so a split there needs a register write at that line.
- **VDP1:**
  - one normal sprite a 16 x 16 cell, 16-colour bank mode;
  - sprite type 0: bit 14 the priority (normal / over everything), the colour bank below;
  - in the reverse of the M92's drawing order, so that the M92's first sprite, which is in front, is VDP1's last.
- **Caches:**
  - 8,192 VDP2 cells for tiles and their split variants (the key: code and variant, a hash table; the victim a cell
    not used this frame);
  - 2,048 VDP1 cells for sprites;
  - only the map rows the lines show are built.

## 2. The check

For each frame, m92ref keeps the raster parts as MAME drew them: the lines, and the ports at that time. satconv gets:
- those parts;
- the VRAM, the palette and the sprite buffer at the frame's end;
- the graphics in the Saturn's 4-bit form.

A model then draws its output:
- VDP1: the commands in order, pen 0 not drawn;
- VDP2: per pixel the highest priority, the ties as above, colour 0 transparent unless opaque, the special priority on
  per-dot codes 8-15.

The result is compared with m92ref's picture, pen for pen:

**All 12 windows x 6 frames: 0 pixels differ.** No warning (rowscroll, wide maps, PF2 group 2, a third VRAM base),
and the caches never full.

| | the most in a frame |
|---|---|
| VDP1 commands | 311 (61,680) |
| new tile cells after the first frame | 174 (43,135) |
| new sprite cells | 182 at a window's start, then up to 50 |
| tile cells in a window's first frame | 2,624 (3,704) |

## 3. What the model takes on trust

- VDP2's priority order at equal numbers, and the per-dot special priority (codes 8-15).
- The opaque colour 0 of NBG3.
- A register write at a line for NBG2's split.
- VDP1's 16-colour bank mode and sprite type 0.

The model is only as right as these assumptions. Ymir, which emulates VDP1 and VDP2, checks them next: a disc that
replays the captured frames through satconv on the Saturn, its pictures against MAME's. Then the console.

## 4. Next

The picture on the Saturn. The slave SH-2 runs satconv:
- VDP2's registers, the VRAM layout (maps, cells, line tables), colour RAM;
- VDP1's command list;
- the line interrupt for NBG2's split.

First as a replay disc of the captured windows (no V33 code), checked in Ymir against MAME frame by frame.
