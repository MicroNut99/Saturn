# 24 - the slave's picture cost (4 Dec 2026)

After V6, the master has time to spare (48 % in a lost game). The slave limits the game: it converts the M92's state
(satconv) and uploads the result to VDP1 and VDP2 for each picture. A frame without a new picture shows the last one.
This round makes the slave's work cheaper. Every figure is from Ymir's console model (`YMIR_T` of docs/10).

## 1. satconv (`tools/pic/satconv.c`)

- **The row checksum** (a row's 41 columns, to skip rows that have not changed): two straight runs instead of a modulo
  on every column, and a rotate by 1 instead of a multiply.
- **A raster part's lines** are filled at once. Rows that need converting are marked by row, and `xm` is worked out
  once per part.
- **`ly->non`**: the count of lines with the layer on, kept by satconv. The upload no longer counts them.
- **`SC_NO_CRAM`**: the game build no longer copies the palette in satconv. The upload reads it from the V33's memory
  (docs/22).

A layer's conversion fell from about 62,000 cycles to 41,000. In the losing game of docs/23, pictures went from 4,316
to 5,307 of 5,635 game frames.

**Check:** `m92ref M92_SAT=1 M92_SRC=1 M92_GPACK=<G.BIN>` (the game's pack, its row-skip path) shows 0 pixels off in all
12 windows and in the title window.

## 2. The upload (`tools/game/sat/main.c`): three ways measured

A scripted game ran 6,000 Ymir frames: a coin, START, fire held and the stick moved, with no menu. Each way was built
from the same sources, with only the upload changed. The convert and upload figures are now run totals divided by
pictures (`gm_stat[5]`, `[15]`). Before this round they were the last picture's alone, a single sample, which misled
the first comparison.

| upload | cycles a picture | pictures (of 3,931 game frames) |
|---|---|---|
| A: as V6 (everything written each picture) | 57,324 | 3,826 |
| B: A + colour RAM and line tables written only where changed (shadow copies compared) | 70,812 | 3,820 |
| **C: A + a VDP1 command's constant words (link, mode, size) written only into slots not used before** | **47,999** | **3,831** |

Way B is slower in the model. Comparing 1,024 colours and 2 × 224 × 2 line words against a copy in memory costs more
than writing them. The model gives VDP2 writes no extra time, so the console could rank B differently. That is not
measured, so B is not used.

Way C is kept. `gm_vdp1_dirty` (set by the menu and the stop report, which draw their own commands into the list)
makes the next upload write every slot whole again. In Ymir, sprites drew right after the menu was opened and closed
(a run with START held at frame 4,000).

## 3. Also

- `tools/ymir/ymir_run.cpp`: `YMIR_PROF_SLAVE=1` profiles the slave instead of the master.
- `rtwork/game_ymir/run.sh` prints the convert and upload averages.

## 4. Where the slave's time goes now (a picture, model cycles)

| | cycles |
|---|---|
| four layers | ~41,000 + 2,800 + 41,000 + 41,000 |
| sprites | ~129,000 |
| upload | ~48,000 |

Sprites are the largest part. They are the next to look at.
