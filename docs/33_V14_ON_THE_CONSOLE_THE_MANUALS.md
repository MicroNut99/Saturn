# 33. V14 on the console, the manuals read, V15

5 Dec 2026. The owner ran V14 (docs/32) on the Saturn and sent a capture: "still some weird glitches at the title. The
game still appears to run slow. Still crashes at the second demo". Then the manuals - Hitachi's SH7604 hardware manual,
the SH-2 programming manual, Sega's hardware manuals and the Developer Tool Kit CD - with: "I think you need to read it
all to program for real hardware correctly". The central place for the Saturn documents is
[MicroNut99/Saturn_BootCamp](https://github.com/MicroNut99/Saturn_BootCamp).

V15 is in `work_claude\game_v15` (`game.cue` + `game.bin`; `build\game.iso` md5 `5d532bf713acd5402332b28182ef6195`).
**Nothing in this document has been on the console yet.**

## 1. V14 on the console

- **The stop.** The report: a CPU address error on the master (vector 9), PC = PR = `00005413` - a V33 instruction
  pointer taken as an SH-2 address - and `MEM CHANGED` with seven of the cart's 64 KB blocks not as loaded, the first
  in the cold code (`0248xxxx`). So the program ran code that was no longer its own. What changed the cart is not known.
  V14 had one writer to the cart, the slave's hash keys at `027F8000`; V15 has none.
- **The speed.** 44-46 game frames a second in the demos (title and BEST PILOTS 60), as V13.
- **The sprites' single frames.** V14's two VDP1 lists did not cure them (137 single-frame events in the capture, V13
  150): the slave read the sprite RAM while the main loop built the next list (section 4).
- **The title.** The same faults at both title passes, and in Ymir: section 3.

## 2. What was read, and what the program did against it

Read as text, not as summaries: the SH7604 hardware manual's sections 4 (exceptions), 5 (interrupt controller), 7.9-7.11
(bus arbitration, master and slave), 8 (cache), 11 (free-running timer, in part); Sega's Dual CPU User's Guide (ST-202),
SCU Final Specifications - Precautions (ST-210), VDP1 User's Manual Supplement, all three whole; of the SCU, SMPC, VDP1
and VDP2 manuals the chapters the program touches, and every "must / prohibited / caution" sentence of those four; of
the Developer Tool Kit CD (1997, Japanese) the programmers' FAQ and SBL's `caution.txt` and `manper.txt`. Not read:
the SH-2 programming manual's instruction pages, the SCSP manual, the SH7604's electrical and serial sections, the rest
of the CD (SGL's and SBL's manuals and sources, 28 MB).

| Rule | Where | The program up to V14 | V15 |
|---|---|---|---|
| CPU access to VDP2 VRAM in display: for VRAM in two banks the CPU's timing must be in **both** banks' cycle registers, and the timing before the first of them "no access" in both | VDP2 manual 3.3, "Read/Write Access by the CPU", figures 3.7, 3.8 | A0 `4567 EEEE`, A1 `4567 EEEE`, B0 `0123 EEEE`, B1 `EEEE EEEE`: the CPU's run began right after a display read, and B1 let the CPU in while B0's names were read | `4567 FEEE`, `FFFF FEEE`, `0123 FEEE`, `FFFF FEEE` |
| A write past the cache does not change the cache's copy; data from the other CPU is read past the cache or after a purge | SH7604 8.4.3, 8.5.3; ST-202 7 | the master read NBG2's scroll and split (the slave's words) and the slave's picture count through its cache; the master wrote `gm_frame_no` and `gm_where_m` past its cache and read them through it; the slave read the menu's `gm_vdp1_dirty` through its cache | every word has one writer, which writes through the cache (a write always reaches memory, 8.4.2); the other CPU reads past the cache |
| The whole cache is purged with the cache off: CE 0, then CP | SH7604 8.4.6, 8.5.5 | the purge bit set with the cache on | `gm_purge` |
| No SMPC command in the 300 µs after V-BLANK-IN | SMPC manual 2.2; SBL's `manper.txt`: "PER_LGetPer in the V-blank end interrupt" | Jo's INTBACK was issued in the V-BLANK-IN handler, tens of µs after it | issued from the V-BLANK-OUT handler |
| After a write that changes an interrupt's request, a read of the device and an instruction before RTE | SH7604 5.7 | the SCU's mask written as each handler's last act | a read of the SCU's status and two instructions follow |
| The A-bus set registers are written after a read of the A-bus has ended | ST-210 No. 11 | written as they came | a read of the cart first |

Confirmed as they were: the cart's `ASR0 = 23301FF0`, `AREF = 13` (ARFEN stays 1, ST-210 No. 33); SCU registers at
cache-through addresses (No. 5); no write to the interrupt status register (No. 7); no SCU DMA at all while the game
runs (Nos. 1, 8, 12); VDP1's registers by words (No. 3), its list from VRAM address 0, FBCR / PTMR set once (1-cycle,
automatic); the FRT read high byte first; GCC's interrupt handlers save MACH / MACL; no code uses the divider.

Figures from Sega's FAQ (measured by Sega): a cache miss is ~7 clocks in WORK RAM-H, 56 in WORK RAM-L; a long write 4
and 14; a word from the cartridge ~25 clocks at the 3-wait setting, "about four times slower than WORK RAM-L"; and
"program so that reads from the CD and reads from the cartridge do not overlap". ST-202: when the two CPUs compete for
an external access one waits - Ymir's model does not count that, which is part of why the console is slower than it.

**Which of these the console's faults came from is not known.** The VDP2 rule is the likeliest for tiles wrong on the
console alone: the master's resume table, the sprites' packed data and the slave's name writes all go through VDP2 VRAM
in display.

## 3. The title: rowscroll, and PF2 in front of the sprites

Found in Ymir, then on the PC (`m92ref M92_SAT=1` on a capture at MAME frames 660 and 720, no input: 8,900 of 76,800
pixels off; V14 the same). The title's logo is three things: sprites (the letters and a black mask), PF2 with
**rowscroll** (the control's bit 6: each line's X from the table at VRAM F800 - the shine), and PF2's tiles of **group
2** (all pens in front of the sprites). satconv had neither ("not seen in the game", docs/14: the runs it was checked
on put a coin in at frame 600, before the logo).

- Rowscroll: each line's X into the line's entry (NBG0 / NBG1 have a line scroll table; a layer with rowscroll has its
  lines written every picture and all 64 columns of a row made).
- Group 2: VDP2 has one special function code a screen, so a picture whose PF2 rows hold group 2 and no group 1 is
  shown with NBG1's special priority by the character (`SFPRMD` 0005, kept a blank with the picture), any other by the
  dot as before (0009).

PC: both windows 0 pixels off, and the 25 older windows (docs/15-25) still 0. Ymir: the logo's frames 8,900 pixels off → 0 where
the logo stands; **124-1,254 pixels off while it moves** (the letters' edges: the sprites' mask a line from PF2 - a
frame apart, section 4).

Also at the title's start: MAME shows one grey frame (its frame 435). V14 showed two frames of red-orange later - the
palette read as the handler wrote it. V15 one grey frame.

## 4. What a picture is made of, and when

`m92ref` (equal to MAME) draws the picture of a vblank from: that frame's ports and raster parts; the tiles as the
vblank finds them - written by the vblank handler **before**; the sprite buffer copied by that handler; the palette as
the **next** vblank finds it. The slave is told at the vblank, when the ports are known, and reads the V33's memory
after it - while the handler writes the next picture's tiles, rowscroll table and palette, and the main loop then
builds the next sprite list.

V15:
- **The palette**: the master copies it as each frame ends, when a colour was written (`glue.c commit`, 2 KB, two
  places in turn, `GM_PSNAP`); the slave, in a blank, takes for the picture shown the copy of the frame after it
  (`pal_apply`, `PAL_LAG` 1) - whole, of one moment. 2 KB of RAM-H freed (`pv_pal`).
- **A rowscroll table**: copied the same way when a playfield has the bit (`GM_RSNAP`).
- **The sprite RAM**: the slave copies it as it takes a frame unless the builder is at work (E0051 bit 7) - then its
  last copy stands; and when the slave is not waiting as the frame ends, the master copies it
  (`GM_SSNAP`, 2 KB, only then).

Tried and not kept (`-DGM_COMMIT_LATE`): the frame given to the slave when the handler has ended. In the console model
32 of 51 pictures of demo 1 (every 40th frame) were not MAME's; given at the vblank, 24. **So about half of demo 1's
pictures are not MAME's in the console model** - by 100 to 5,000 pixels; the few frames checked before (3900, 5600, ...)
happened to be right. Neither order is the board's: the slave would have to read the tiles and sprites before the
vblank and the ports after it. Open, and the next thing for the picture.

## 5. Speed

`tools/ymir/prof.py` over the attract cycle: 64 % of the master's instructions fetched from the cart were in 34
functions (24 KB). `rtwork/sat/hot_v6.txt` = hot_v5 + those. Room in RAM-H: the dispatcher's block table gone
(`V33_NO_BLK`: 8,192 entries never hit), the master's stack 8 KB (0.6 KB used). Console model, demo 1: 52.0 → 56.4
game frames a second. The console was 44-46 at 52: its number for V15 is the CREDITS page's SPEED.

## 6. For the next stop

- The cart's sums by 4 KB blocks (sum and xor, kept in WORK RAM-L, `gm_fine_set`): the stop report's second page
  (it alternates) lists the blocks changed - address, sum now less sum as loaded, xor. `tools/game/fsum.py COLD.BIN
  G.BIN <address> <sum> <xor> ...` gives the long that changed and its new value (the build's `COLD.BIN`:
  `rtwork/kit15`).
- The CREDITS page: `CART nnnn aaaaaaaa` (blocks changed now, the first), `K` (pictures drawn with the sprite list
  before), `N` (pictures with more names than a list).
- Nothing writes the cart after the load: the slave's hash keys are in WORK RAM-L.

## 7. Checked, in Ymir's console model

24,000 frames of the attract mode with no input: through; the pad and the menu (START held, the CREDITS page) with the
INTBACK in V-BLANK-OUT; the stop report (`-DSTALL_TEST=4`); pictures against MAME as above. `tools/ymir/shots.sh`,
`shotcmp.py`.

## 8. Open

- The console: all of it.
- What changed the cart in V14.
- The picture's order (section 4): half of demo 1's pictures; the logo's edges while it moves.
- The master's speed: `v33_irq_vector` (2.7 %), the sprite builder (17 % of the master's instructions), a dispatch
  cache in RAM-H; the V33's VRAM and sprite RAM are in WORK RAM-L (14 clocks a long write).
