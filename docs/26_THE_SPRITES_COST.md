# 26 - the sprites' cost (4 Dec 2026)

docs/24 left the sprites as the slave's largest part: about 129,000 cycles a picture. This round measures where those
cycles go and removes most of them. Every figure is from Ymir's console model, using the same scripted game as docs/24
(6,000 Ymir frames: coin, start, fire held, the stick moved).

## 1. Measured

A test build (`EXTRA=-DSPRPROF`, `rtwork/game_ymir/sp.sh`) adds run totals for the sprite work's three parts, the
command count and the new cells (`gm_sprprof` in `main.c`).

| part, cycles a picture | before | after |
|---|---|---|
| the list: each entry's place, sorted by layer | 23,252 | 23,223 |
| the loop: each sprite's tiles -> VDP1 commands | 103,564 | 33,385 |
| the commands copied in reverse, and the rest | 12,024 | 47 |

The game drew 130 commands a picture, with 0.43 new sprite cells and 0.58 new tile cells. So the loop was spending
about 800 cycles a command, while unpacking cells cost almost nothing. The compiled loop showed why: `spr_cell`
(rarely called) was inlined into it, and the loop ran out of registers and spilled to the stack on every tile.

## 2. Changed (`tools/pic/satconv.c`)

- `spr_cell` is out of line (`noinline`).
- The loop keeps `skey`, `suse` and the frame in locals, and reads an entry's four words once.
- A sprite entirely above or below the screen is skipped before its tiles. A column off the screen in both places on
  the 512-wide circle is skipped before its rows.
- A tile's cell is looked up once, not once for each of the two places.
- The commands are written from the top of `cmd[]` down. The M92's first sprite ends last, as VDP1 must draw it, so
  the copy in reverse is gone. `sc_out.cmds` points at the first command; `main.c` and `m92ref` read from there.

Tried and dropped: keeping each entry's layer with its place, so the sort does not read the sprite RAM again. It was
24,677 against 23,223, which is noise. The list's cost is the first read of 2 KB of sprite RAM from RAM-L after the
slave's cache purge, not the second pass.

**Check:** `m92ref M92_SAT=1 M92_SRC=1` with the V7 pack shows 0 pixels off in all 22 windows (docs/14's 12, docs/25's
10) and in the title window.

## 3. Results (the normal build, `run.sh`)

| | V7 | now |
|---|---|---|
| converting a picture | 310,501 cycles | 231,556 cycles |
| pictures | 3,829 of 3,928 game frames | 3,865 of 3,924 |

## 4. Where the slave's time goes now (a picture)

| | cycles |
|---|---|
| layers 0, 2, 3 | ~42,000 each (layer 1 ~2,800) |
| sprites | ~56,600 (list 23,200, loop 33,400) |
| upload | ~48,000 |

Most of the layers' cost, like the list's, is reading the M92's VRAM and sprite RAM out of RAM-L after the cache
purge: about 29 rows of 41 entries for each layer. Two ways to make that cheaper, neither measured yet:

- the master marks the rows it writes;
- the slave's DMA copies the regions while it works on something else.

## 5. Kit

V8: V7 plus this round. `S:\!\Saturn\work_claude\game_v8\`. The loading screen says V8.
