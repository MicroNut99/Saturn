# 50 - SAROO: the cart loaded through work RAM; V31

8 Dec 2026. The owner, two photographs of V30 on **SAROO** (github.com/tpunix/SAROO - an ODE in the cartridge slot: it
answers for the CD block and gives the RAM cart, from one FPGA): "This happens on Saroo."

## 1. What the photographs say

**The stop report** (`STOPPED - THE MASTER CPU`, drawn by the slave, `WHY 0002`: no blank on the master for 3 s):
- `AT M S 0006 0001`: the master in `gm_save_step` - the high scores' save after BEST PILOTS (save.c, Jo's backup, the
  BIOS's backup library);
- `EXC M S 0009 0000`: **a CPU address error on the master**, `EXC PC 02008FBE`, `PR 02007708`; the master's PC at the
  last two blanks 0200916E / 02007624, PR 02007006. **0x02000000 is SAROO's own program** (its `Firm_Saturn`, linked at
  0x02000000, CS0): SAROO replaces the BIOS's backup library with its own (`game_save.c`, the saves on the SD card).
  Built here from the source (`sh-elf-gcc`, not the owner's firmware's build): PC-1 and PR fall in its `access_data`,
  the exception's PC past it where the library's `memcpy` / `memset` lie - a copy with a bad size or address, from the
  save's blocks in SAROO's own memory (0x220A4000);
- **`LOAD BAD 0038`: at the load, 56 of the 64 KB blocks were not as the build's sums** - nearly all the cart (COLD.BIN
  and G.BIN, 4 MB). The loading screen shows MEMORY BAD then for 10 s.

**BEST PILOTS**: sprites in pieces over the table - G.BIN's sprites in the cart not as loaded.

## 2. Why

Up to V30 COLD.BIN and G.BIN went from the disc straight into the cart: Jo's reader moves the sectors from the CD
block's data port (A-bus CS2) to the destination by the SH-2's DMA - here CS2 to CS0, both SAROO's FPGA. The real CD
block and the Action Replay cart keep that (the Fenrir: MEMORY RIGHT); SAROO did not. Inferred, not measured: the
same writes may have reached SAROO's own memory - its save's blocks - and its save then copied with a wrong size.
SAROO's default for the cart is 4 MB (`cdblock_off`: `CS0_RAM4M`; `saroocfg.txt` `exmem_4M` / `exmem_1M` per game).

## 3. V31

- `main.c cart_load`: COLD.BIN and G.BIN read 64 KB at a time into work RAM (the V33's page C, the slave's tables
  later), copied into the cart by the CPU and read back; a chunk not the same is written again (3 tries) -
  `gm_cart_rewrites`, the CREDITS page's CART line `W nn`.
- `pgs.c gm_cart_repair`: the same, 1 KB at a time through the master's stack, the file opened once.
- Nothing else reads the disc into the cart (the far pieces and the repairs' last resort go into RAM).

Ymir: the attract mode 12,000 frames as V30 (56.1 game frames a second, the load no longer); `-DREPAIR_TEST=5000`:
3 repairs, none bad, the game goes on. Kit `work_claude\game_v31` (`GM_VER` 31, `build\game.iso` md5 `6b2b1899...`).

**What it will not do / not known:** whether SAROO's save works with the cart loaded this way - if the save's crash
has another cause, V31 stops there the same (the report will say `AT M S 0006`). On the Fenrir V31 is V30 with a
slower load (the cart copied by the CPU).

## 4. V32 - SCREEN DIAGS off by default

The owner, of the BEST PILOTS photograph's top line: "It should be switch off by default." `menu.c DIAG_DEF` 0 (on
since V25). A saved choice still wins: a console whose save has it on keeps it on until it is switched off in
OPTIONS. Kit `work_claude\game_v32` (`GM_VER` 32, `build\game.iso` md5 `501b9904...`): V31 + this.
