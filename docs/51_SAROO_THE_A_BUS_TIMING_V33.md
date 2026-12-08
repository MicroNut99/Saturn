# 51 - SAROO: the A-bus timing; V33

8 Dec 2026. The owner, a 0.95 s video with no words: V31/V32's loading screen standing at
`READING COLD.BIN` / `NO COLD.BIN, OR TOO BIG` - the program stopped before the game. docs/50's change (the cart
loaded by the CPU, read back, written again up to 3 times) found the cart not keeping what was written and gave up.
So docs/50's guess (the CD block's DMA into the cart) was wrong: the cart itself did not keep the CPU's writes either.

## 1. The cause, in SAROO's source

SAROO (github.com/tpunix/SAROO, `aaf0988`, read here):
- its Saturn program sets the SCU's A-bus timing `ASR0` (0x25FE00B0) to **0x38803880** at its start (`crt0.S`) and
  again after the BIOS's clock change (`game_load.c`) - more wait states on CS0 and CS1 for its FPGA;
- `game_patch.c` **removes the write of 0x23301FF0 to ASR0** (the 4 MB cart's value from Sega's documents) in every
  cart game it patches - KOF95, KOF97, Real Bout Special, SRMP7, Groove on Fight, Marvel Super Heroes (`0x2122`,
  the `mov.l r2,@r1`, made `0x0009`, a NOP), with the comment "need change to 0x34403440";
- it finds those games by their product number; ours is blank, so nothing was patched.

Our program wrote 0x23301FF0 at its start (`main.c jo_main`). With it the A-bus ran too fast for SAROO's FPGA:
- **the cart** (CS0 0x22400000): V30's LOAD BAD 56 and BEST PILOTS' sprites in pieces; V31's NO COLD.BIN;
- **SAROO's own program at 0x02000000** (CS0 too - its backup library): V30's address error inside it at the
  high scores' save (docs/50 section 1).

One cause for all three. The DMA was not it.

## 2. V33

- `main.c`: SAROO is found by its ID register - **0x25807000 reads 0x5253 ("SR")** (SAROO's `SSMaster.v`); then ASR0 is
  left as SAROO set it. Anywhere else 0x23301FF0 is written as before (the Fenrir with the Action Replay: unchanged).
- A failed load now says what failed, for a photograph: `COLD.BIN: NOT ON THE DISC / SIZE n / DISC READ FAILED AT n /
  CART NOT KEEPING DATA AT address`, and `CART WRITES REDONE n`, `SAROO` when it was found.
- The load through work RAM (docs/50) stays: it costs a little time and checks every word.

Ymir (the console model, 4,000 frames): loads, the attract mode as V32 (median 60 pictures a second). Ymir does not
model SAROO, nor the A-bus timings: the SAROO path is not run here. Kit `work_claude\game_v33` (`GM_VER` 33,
`build\game.iso` md5 `473bc4af...`).

**What it will not do / not known:** whether 0x38803880 is all SAROO needs - it is what SAROO's own program sets and
what its patches leave in place. If SAROO still stops, the loading screen now says where. On the Fenrir V33 is V32.
