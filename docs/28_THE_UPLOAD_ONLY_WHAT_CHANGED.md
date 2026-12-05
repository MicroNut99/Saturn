# 28 - the upload sends only what changed (5 Dec 2026)

After docs/27 the upload was about 48,000 cycles a picture, nearly all of it writes over the B-bus to VDP2 and VDP1.
All figures are from Ymir's console model (docs/24's scripted game); the test counters are `SPRPROF`'s
(`rtwork/game_ymir/sp.sh`).

## 1. Measured

| upload part, cycles a picture | V9 | V10 |
|---|---|---|
| the colours (128 cache lines purged, 1,024 read and written) | 19,667 | 13,198 |
| layers 0-1's line tables (2 x 224 x 2 words) | 13,080 | 2,309 |
| layers 2-3's registers, the line windows, BGON | 9,497 | 1,787 |
| the VDP1 commands | 5,840 | 5,847 |
| **the upload** | **~48,000** | **22,938** |

## 2. The lines: `lchg`

A layer's 224 lines come from a few raster parts: the first and last line, the map, X and Y (at most 8). satconv
(`layer`) keeps the parts it used and sets `ly->lchg` when they differ from the last picture's.

When it is clear, the upload writes nothing for that layer:

- no line table (layers 0, 1);
- no new split for layer 2 (its values stay in `nbg2_*`);
- no scroll registers for layer 3;
- no windows or BGON when no layer changed.

A test build (`UPCHECK`) reads the skipped tables back from VDP2 VRAM and compares them: 0 differ in 3,838 pictures.
docs/24's way B, comparing shadow copies in the upload, was slower than writing. This costs a few comparisons a raster
part.

## 3. The colours: the master counts its palette writes

`vsites.lua` over the same four MAME runs, on 0xF8800-0xF8FFF (`rtwork/vsites/psites.txt`), finds two instructions.

| instruction | writes over the four runs |
|---|---|
| 0x33a9a (the clearing routine, which also writes VRAM) | 245,760 |
| 0x33fa1 | 15.7 million (~70 a frame) |

- **shgen `--psites`**: after their stores, `pbump` raises `gm_pgen`.
- `rt.h` and the fallback count palette writes too.
- The upload reads `gm_pgen` past the cache before anything else. When it hasn't moved since the last upload, the
  colours are skipped: no purge, no reads, no writes.
- They are sent anyway every 32nd picture, and after the menu or the stop report (`gm_vdp1_dirty`).
- `UPCHECK` compares colour RAM with the palette whenever they are skipped: 0 differ.

The game writes its palette in about two pictures of three, so this saves a third of the colours' cost.

## 4. Results (the normal build: `run.sh`, which gives `VSITES` and `PSITES`)

| | V9 | V10 |
|---|---|---|
| converting a picture | 139,773 cycles | 143,078 cycles |
| the upload | 47,890 cycles | 22,938 cycles |
| the master's spare time | 62.7 % | 62.5 % |
| pictures | 3,839 of 3,899 game frames | 3,822 of 3,880 |

The slave now works about 166,000 cycles of a frame's ~447,000. The ~1.5 % of game frames with no picture are not its
time; the share is the same since V8. The likely cause is the master finishing two game frames between blanks. That is
not measured yet.

## 5. Kit

V10: `S:\!\Saturn\work_claude\game_v10\` (the loading screen and the stop report say V10). It is V9 plus this round.
