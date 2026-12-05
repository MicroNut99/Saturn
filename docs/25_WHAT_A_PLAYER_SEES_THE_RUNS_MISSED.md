# 25 - what a player sees that the runs missed: the second player, the weapons at low power (4 Dec 2026)

The graphics pack (docs/22) holds only the tiles and sprites that MAME runs drew. Step 1's run (`play_inputs.lua`)
pokes the cheats from frame 1200, MAXIMUM POWER among them (`0xE2855 = 0x38`, the MD+FX port's table). Its ship
therefore never shows the weaker weapons a player has for most of a game. No run had a second player.
On the Saturn, a code that is not in the pack draws blank.

## 1. Measured in MAME (`gfxuse.lua`, every 4 frames, 66,700 frames)

| run | play | codes the V6 pack lacks |
|---|---|---|
| `gnp/play_np.lua` | play_inputs, cheats lives and invulnerable only | 443 sprite codes (no tiles) |
| `g2p/play_2p.lua` (new) | two coins, 2 Players Start, both pads, both invulnerable with lives held | 607 more sprite codes |

Each run's first frames with new codes were captured (`tools/pic/capture.lua`: 4 + 6 windows). `m92ref M92_SAT=1`,
pixels off against MAME:

| window | V6 pack | new pack |
|---|---|---|
| no max power 26300 / 42150 / 48750 / 51350 | 11,048 / 0 / 3,214 / 16 | 0 / 0 / 0 / 0 |
| two players 4160 / 8010 / 15760 / 41760 / 42410 / 62460 | 10,667 / 488 / 102 / 1,667 / 0 / 7,487 | all 0 |
| the 12 windows of docs/14 | 0 | 0 |

## 2. The room: G3.BIN in VDP2 VRAM

The cart had 684 bytes free. Packing the tiles does not help: they are dense, and byte or nibble masks make them
larger (1,185,760 -> 1,214,756 / 1,333,843 bytes). Moving satconv's hash keys out of the cart would have put a lookup
on the slow B-bus.

Instead, the packed sprites past the cart's room go to **G3.BIN**, loaded into VDP2 VRAM 0x30000-0x3FFFF. The tile
cells end at 0x1FFFF and the resume hash fills 0x20000-0x2FFFF.

- `pack_game.py` fills G.BIN to the hash keys (0x240000 bytes) and writes the rest to G3.BIN. No packed sprite crosses
  the cut.
- `satconv` reads a sprite at `sprs_cut` or past it from `sprs_over`.
- `main.c` reads G3.BIN through the V33's memory into VRAM, as G2.BIN is.
- `m92ref` reads it too. With G3.BIN blanked, 8 of the 16 windows go wrong; with it, all are 0 pixels off. So the
  path is in use and right.

| | bytes | room |
|---|---|---|
| G.BIN | 2,359,296 | full |
| G2.BIN | 105,012 | 110,592 |
| G3.BIN | 31,596 | 65,536 |

**Found in Ymir, not on the PC:** `vdp_init` cleared VDP2 VRAM 0-0x3FFFF after the files were read, which wiped
G3.BIN. It now clears to 0x30000. With Ymir's memory read back after 3,000 frames (`ymir_run ... 0x25E30000 4085`),
VDP2 VRAM equals G3.BIN byte for byte.

## 3. The second player

- Pad 2 is MAME's `P1_P2` high byte (read from MAME's own port list): right 0100h, left 0200h, down 0400h, up 0800h,
  button 2 4000h, button 1 8000h.
- X / Y / Z on pad 2 put in coin 2 (`COINS_DSW3` 08h). A tap of its START is 2 Players Start (02h). AUTOFIRE applies to
  both pads; the menu is pad 1's alone.
- The cheats stay player 1's. Player 2's addresses (0xE229B, 0xE28EA / 0xE287D, 0xE28D5) are known. Poking them while
  no second ship is in play would write another object, so they are not used until a way to tell is measured.
- `ymir_run` has `YMIR_PAD2`. In Ymir two players start, both fly and score on their own pads, then GAME OVER.

## 4. The code a player at low power runs

The run without MAXIMUM POWER was logged (`glog5`, `gamelog.lua`). The PC check (`ghost NOPOWER=1`, new) equals MAME:
155,804 of 155,805 interrupts, with 36 transient states. On the Saturn its code not in the translation runs on the
fallback:

- 1,549,471 V33 instructions over the whole game;
- at most ~230,000 in 4,096 frames, ~56 a frame;
- 6,234 instructions, of which 863 are run 100 times or more.

The two-player run was logged too (`glog6`; `ghost NOPOWER=1 TWOPLAYER=1`, new, pokes player 2's lives and
invulnerability as the script does). It equals MAME: 154,615 of 154,616 interrupts, with 34 transient states. Its
fallback ran 3,624,187 instructions, at most ~425,000 in 4,096 frames, ~104 a frame.

The master has 48-64 % of a frame spare, so this is left on the fallback. There is no cart room for more code anyway.
Across step 1's whole run, about 15 % of the translation's lines (13,010 of 87,022) run fewer than 10 times or never (gcov counts of the PC
check). Moving such code back to the fallback is the way to win cart room if it is needed.

## 5. Kit

`S:\!\Saturn\work_claude\game_v7\` (`game.cue` / `game.bin` with the songs, built on the owner's PC by
`make_disc.sh`; the data track `build\game.iso`, md5 fc7000ce...). The loading screen says V7. It carries docs/24's
slave work, this pack (`rtwork/gamecd7`, from `gfx_all3.txt` = gfx_all + the two runs above) and player 2.

To try on the console: two pads, X on pad 2 for its coin and START on pad 2 to join; a game without cheats (the
weapons at low power).
