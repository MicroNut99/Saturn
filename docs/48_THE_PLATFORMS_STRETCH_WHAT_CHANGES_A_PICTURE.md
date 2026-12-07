# 48 - Inside of Ruins' platforms stretch: what changes each picture

7 Dec 2026, after V28. The owner: "continue" - the platforms stretch of his V27 capture `2026-12-07_13-29-50.mp4`
(0:47-1:01, 49-56 pictures a second, L 170-236 k; docs/47 section 4).

## 1. A memo of name changes - tried, dropped

docs/47's guess: the ~85 PF2 entries changed a picture go back and forth between the same few tiles, so the last
changes of a layer (old key -> new key: both cells and the new name word) could skip both look-ups.

- First form (good while no tile cell changed hands): **worse** in the model - the platforms 131 -> 138 k a picture
  for the layers; a new cell comes ~1.1 times a picture and emptied the memo every time.
- Second form (each cell checked against its tile): on the PC (`m92ref`, satconv with `-DSC_TRM_STAT`) **2 hits in 570
  changes** in the Area 5 window (MAME frame 43,135).

The changes there, one by one (a scratch build printing each): **columns 23-25 of every PF2 row change every frame,
each to a different tile** - an animated strip three tiles wide down the screen, a new animation frame each frame from
a large set of tiles already in cells (2-40 new cells a frame against ~130 entries). Nothing repeats within a few
frames: the memo was taken out. (PC: both forms 0 pixels off in the 12 windows; 23,700 frames equal to V28's frame for
frame, the cells held included.)

## 2. Small cuts - measured, two dropped

- `satconv.c` layer(): the rows needed counted as they are marked, the picking of rows to visit stopped at the last;
- `main.c` `gm_name_put`: a list's layer starts set when the layer changes;
- `main.c` `vdp1_list`: words 0-1 and 6-7 of a sprite command as longs - four writes into VDP1 VRAM a command, was five.

Model, the platforms (`fullpad` to 44,000, `-DSC_LPROF -DLPROF_FROM=40950`): V28 163 k a picture (layers 131 k), with
the three 166 k (134 k) - within one run's difference from another (the game's own path moves with the build). The
first two are taken out. The third is kept: the console's figures say a sprite command costs it about twice the
model's (S 53-75 k for 160-230 commands, the model ~140 cycles a command) - the model has no time for VDP1 VRAM.

## 3. Where that leaves the stretch

What a picture there holds, in the model: ~130 PF2 entries changed (the strip), ~195 gone through, ~200 sprite
commands. Each changed entry costs both cell look-ups and the name word; each is a different tile. Nothing left in
satconv takes a large part alone (docs/47 section 4). On the console it adds to 170-236 k of layers and 53-75 k of
sprites, and a picture past the frame waits for the next blank (B 145-196 k): 49-56 pictures a second.

Two ways on, put to the owner:
- **the strip at 30 a second while the slave is behind**: PF2's entries changed in place (not the columns the scroll
  brings in) left to the next picture when the picture before missed its blank - about half the strip's work in the
  busy moments; the strip one animation frame behind on those frames (the arcade's picture is not matched there);
- **the sprites' list built by the master** while it waits for its next frame - the slave's S taken off it; the
  master's spare time in Area 5 on the console is not known, and the game's own speed (G) could drop.
