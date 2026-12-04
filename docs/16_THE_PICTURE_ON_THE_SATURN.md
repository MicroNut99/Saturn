# 16 - the picture on the Saturn's own video chips, in Ymir (4 Dec 2026)

docs/15's conversion (`tools/pic/satconv.c`) now runs on the Saturn and programs VDP1 and VDP2 for real: the picture
replay disc, `tools/pictest`. It has no V33 code. It replays the captured windows' video state frame by frame (the
captures of docs/14, packed by `pack.py`), converts each frame and shows it. Ymir emulates VDP1 and VDP2, so its
pictures check what docs/15's model took on trust.

## 1. The disc

- **Jo Engine** boots, reads the files, and is then left alone. The video chips are programmed in `main.c`, and the
  VBLANK and timer 0 interrupt handlers are its own.
- **VDP2:**
  - 320 x 240, colour RAM mode 0 (1,024 colours);
  - VRAM in four banks: cells in A0 / A1, the maps in B0, line tables and the back colour in B1;
  - access cycles: A0, A1 `4567 EEEE`, B0 `0123 EEEE`, B1 CPU only;
  - NBG0 / NBG1 line scroll X and Y, each line;
  - NBG1 per-dot special priority on colour codes 8-15;
  - the priorities of docs/15.
- **NBG2's raster split** (PF1's status bar from line 224) at SCU timer 0: the map registers and the scroll written
  at that line.
- **VDP1:** 16-bit frame buffer, changed and erased each frame; a normal sprite command a cell (16-colour bank mode,
  end codes off).
- `pic_snap` says which frame is on screen. Ymir's runner writes a picture each time it changes (`YMIR_SNAP`).

## 2. What Ymir showed, and the fixes

| | |
|---|---|
| TVSTAT's VBLANK reads 1 while the display is off | frames counted by the VBLANK-IN interrupt instead |
| the SCU masks every interrupt when it gives one | each handler writes the BIOS's mask back (as Jo Engine does) |
| the cells were copied by longwords from a 2-byte aligned array (the dots at each cell's corner) | the cell arrays 16-byte aligned. On the console this would have been an address error |
| NBG2 / NBG3 lines run on in Y past 512 into the next plane | for them, all four planes show the map of the part on screen, switched at the split |
| a write of SCYN2 restarts NBG2's line count | at the split, SCYN2 = that line's own map row |
| timer 0 one line early | T0C = the split line + 1 (`SPLIT_ADJ`); the console decides |
| Ymir's picture has R in the low byte | `ymir_run` writes its PPMs that way now |

## 3. Result

**All 12 windows x 6 frames: Ymir's pictures equal the PC model's, 0 pixels off** (`piccmp.py`, colours compared at
5 bits). The PC model equals MAME (docs/15). So in Ymir the M92's picture is drawn by VDP1 and VDP2 exactly as MAME
draws it, in every window of all six areas.

## 4. Next

The game build: the V33 code (master SH-2, docs/13) and this picture (slave SH-2), fed by the game's own writes
instead of the captures. Then the console.
