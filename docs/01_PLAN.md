# 01 - the plan: R-Type Leo on the Saturn (3 Dec 2026)

## What the arcade has, what the Saturn has

| | Irem M92 (R-Type Leo) | Saturn |
|---|---|---|
| main CPU | NEC V33, 9 MHz (MAME: 150,000 cycles a frame, 60 frames a second) | 2 x Hitachi SH-2, 28.6 MHz |
| program | 768 KB of ROM (h0/l0 256 KB each, h1/l1 128 KB each) | 2 MB of RAM + the 4 MB RAM cart |
| background | GA23: 3 tile layers of 8x8 4-bit tiles, 64x64 or 128x64 tiles each, scroll per layer, per-line scroll, a raster split | VDP2: 4 tile planes (NBG0-3) + a rotation plane, line scroll on NBG0/1, 512 KB VRAM |
| sprites | GA21/GA22: up to 256 entries, each 1-8 x 1-8 tiles of 16x16, 4 bits | VDP1: a command list, 512 KB VRAM |
| colours | 2,048 of 15 bits | VDP2 colour RAM: 2,048 of 15 bits (mode 1) |
| screen | 320 x 240 | 320 x 224 / 240 |
| graphics ROM | tiles 2 MB (c0-c3, 65,536 tiles), sprites 4 MB (000-030, 32,768 sprite tiles) | - |
| sound | V35 CPU + YM2151 + GA20 PCM | SCSP (32 voices, 68EC000) + CD audio |

No Saturn cart can carry the arcade board in an FPGA. The game has to run as software.

## The way

- **The program:** translated ahead of time from V33 to SH-2 code, the way Gate of Thunder's HuC6280 code was. It is
  not emulated an instruction at a time.
  - The translation is checked against MAME frame for frame on the PC first: RAM, VRAM, palette and sprites after each
    frame.
  - It runs on the master SH-2.
- **The picture:** the arcade's video chip state is turned into Saturn work each frame, on the slave SH-2. The state
  is the tile layers' VRAM, scroll and control, the sprite list and the palette.
  - The three tile layers become VDP2 planes.
  - The raster split (the status bar) becomes a plane of its own or a line window.
  - The sprites become a VDP1 command list.
  - The tiles and sprite tiles an area uses are loaded from the CD into the RAM cart at the area's start. The ones on
    screen are copied into VDP1 / VDP2 VRAM as they appear.
- **The sound:**
  - The music as CD audio tracks (as R-Type Leo 32X does through MD+).
  - The effects as PCM samples on the SCSP (that port's `tools/sfx` already takes them out of the arcade's sound).
  - The arcade's sound CPU and FM chip are not run.

## Steps

1. **Measure in MAME** (docs/02): is there time and memory for it?
2. The translator, on the PC, against MAME.
3. The picture on the PC, the Saturn's way, against MAME's frames.
4. The first Saturn build (libyaul), in Ymir (the owner's choice), then on the console (Fenrir, 4 MB cart).
5. The sound, the options menu, the save (the Saturn's backup RAM).
