# 27 - the master counts its VRAM writes; the slave reads only the rows written (5 Dec 2026)

After docs/26 the slave's largest part was the layers: about 42,000 cycles each for three of them. Most of that is
reading the M92's tile maps out of RAM-L after the slave's cache purge (about 29 rows of 41 entries a layer) just to
learn, by checksum, that a row has not changed. All figures are from Ymir's console model, using docs/24's scripted
game.

## 1. The bound, measured first

A test build took a row as unchanged whenever its columns were as before, without reading it (wrong pictures; a bound
only). The layers fell from 174,471 to 61,697 cycles a picture, so up to ~113,000 cycles a picture were in that read.

## 2. Who writes VRAM (MAME)

`tools/game/vsites.lua` taps MAME's writes to 0xD0000-0xDFFFF and logs the writing instruction (`CURPC`). It was run
over four runs: step 1's run, the run without MAXIMUM POWER, the two-player run (66,700 frames each) and `cs.lua`
(14,000 frames).

- 65 instructions write VRAM in all (`rtwork/vsites/all.txt`; step 1's run 63, each other run 2 more).
- They are word moves, AND / OR on memory, and `rep stosw`.
- They make ~30 million writes in a game, ~450 a frame.

## 3. The counts

- `glue.c`: `gm_vgen[256]`, one count for each 256 bytes of VRAM (a map row), and `gm_vall`.
- **shgen `--vsites <list>`**: after a store by a listed instruction (`rep stosw`'s too: it stores through the same
  path, `wr_mem`), `vbump` raises the row's count. The V33 address is `r0` + the base register - `v33_mem`. SR is saved,
  so the flags the next instruction reads are kept.
- `rt.h` (`V33_VGEN`): the functions still in C count too, and so does the fallback (`v33c_wb`).
- The count is always raised after the write.

`build.sh` turns all of this on when `VSITES` is given (`rtwork/game_ymir/run.sh` gives it). Two mistakes on the way:

- `gen_c.c` is compiled with `build.sh`'s own flags, not `EXTRA`.
- The first hook took `r0` for the address, but `r0` is an offset from the segment's base.

## 4. The slave (`tools/pic/satconv.c`, `in->vgen`)

- A row whose columns (`tag`) and count are both as last time is skipped without reading.
- The count is read **past the cache**, before the row.
- Before the row's data is read, its 16 cache lines are purged (`SC_ROW_FRESH`). Layers 0 and 2 share PF1's map, so
  without the purge layer 2 could pair a fresh count with data layer 0 had cached before the master wrote the row: a
  row wrong for good.
- **The safety net:** one row per layer per picture is read anyway. A change found there with no count is a write the
  list missed. The slave first re-reads the count for a while (up to 20,000 reads): the master raises it a few
  instructions after its write, and an interrupt can fall between the two. If the count still hasn't moved, `vbad` is
  counted and the counts are not used again; every row's signature is cleared, so the next picture reads everything.
- **The stop report** has a new line, VRAM MISSED: the number of misses and the first missed row.

## 5. Checked

- `SC_VGEN_CHECKALL` (a test build) reads every row the counts let go and compares it. `vbad` = 0 over 2,065 pictures
  of the one-player game and 1,974 of a two-player game (`YMIR_PAD2`). Before the uncached counts and the purge it was 1
  (picture 302, row 24).
- The PC model (`m92ref`, no counts) is unchanged: 0 pixels off in docs/26's windows.

## 6. Results (the normal build)

| | V8 | V9 |
|---|---|---|
| converting a picture | 232,386 cycles | 139,773 cycles |
| layers 0 / 1 / 2 / 3 | 42,368 / 2,688 / 41,856 / 42,112 | 15,360 / 2,560 / 14,464 / 14,592 |
| the master's spare time | 63.1 % | 62.7 % |
| pictures | 3,865 of 3,924 game frames | 3,839 of 3,899 |

The pictures the model misses (~1.5 %) are not the slave's time: the share is the same in both builds. The headroom is
for the console, which runs 5-14 % slower than the model.

## 7. Also

- The stop report's test (`STALL_TEST`, or `STALL_TEST=2` with the interrupts left masked) shows the page in Ymir.
- The slave's wait for the vblank before the upload now gives up after 3 s and draws the report itself, in case the
  master's interrupts stop.
- A false alarm while testing: a 2,000-frame Ymir run ends before the game has loaded (it needs ~2,000 frames).

## 8. Kit

V9: `S:\!\Saturn\work_claude\game_v9\` (the loading screen and the report say V9). It is V8 plus this round.
