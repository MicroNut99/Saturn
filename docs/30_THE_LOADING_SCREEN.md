# 30 - the loading screen (5 Dec 2026)

The owner: the game takes time to load, and the black screen behind the loading text can be a picture. His picture is
`splash_loading.jpg` (320 x 240, in the MD+FX port's `Art\` folder on his PC; his art, so it is not in this
repository).

## What it is

- **The size:** 320 x 240, the screen mode the game runs in, shown one to one. A CRT hides the edges: what matters
  goes inside the middle 288 x 208.
- **`tools/game/pack_load.py <picture> <out folder>`** makes LOAD.BIN: 320 x 240 words of the Saturn's 15-bit colour.
  A picture of any other size is scaled to cover 320 x 240 and cut at the middle. `build.sh` puts LOAD.BIN on the disc
  when the data folder has one. With none, the screen is black as before.
- **`main.c`** reads LOAD.BIN first, into the V33's memory, and shows it with Jo Engine's `jo_vdp2_set_nbg1_image`
  (NBG1's bitmap, VDP2 VRAM 0x00000-0x3FFFF) behind the text.
- **The text** is where and how it was (the owner): white, upper left, three lines, no box.

## What had to move

The picture's bitmap and Jo's text screen live in VDP2 VRAM, and so do two of the game's files:

- G3.BIN at 0x30000, inside the bitmap's last 48 lines;
- G2.BIN at 0x65000, over Jo's text screen. Written there during the load, it filled the screen with characters.
  Before the picture that was on black too, from V5 on.

Both files are now read into the V33's memory after PRG.BIN (G3.BIN in page D, G2.BIN in pages E-F: 161 KB of the
192 KB free there) and held. They are written to VRAM at the end, with the display off, just before `vdp_init`; then
the held copies are cleared.

## Checked

In Ymir the picture is whole from the first loading line to the last, the text is on it, and the game starts and plays
as V11 (the same scripted game: 3,759 pictures of 3,817 frames, fallback 4,729).

## Kit

V12: `S:\!\Saturn\work_claude\game_v12\` (the loading screen and the stop report say V12). It is V11 plus this.
