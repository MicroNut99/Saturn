# 55 - The final build: V30

8 Dec 2026. The owner: "There are audio issues with v36 so v30 is still the only one that really works. I have a report
of a CDR working and We know Fenrir20 and 21 work. So that leaves Saroo and I will have to build a Saturn for that.
Commit up to v30 as the final and note the work arounds in the readme."

## 1. V30 is the final build

- The source in this repository is V30's (`tools/game/sat` as at commit `7b7099d`, `GM_VER` 30). The owner's release:
  `work_claude\R-Type_SegaSaturn_v30` (the disc `R-Type_Leo_SegaSaturn_v30.cue` / `.bin`).
- **V31-V36 are withdrawn** (docs/50-54 are their record):
  - V31-V33 loaded the cart by the CPU and stopped at the load on the owner's consoles (`NO COLD.BIN`);
  - V34-V36 were V30's disc patched (no source build was possible: the build workspace went with the container) - the
    SAROO timing, diags off, a product number, a small first file; none changed the 21-pin Fenrir's A button, and V36
    has audio faults. Their patch tools are removed from the tree (in the history: `tools/patch`, commit `b1f63c1`).

## 2. What runs it (the owner's word)

| | |
|---|---|
| Fenrir, 20-pin | works |
| Fenrir, 21-pin | works with **Z** (full boot) or **C** (boot the cartridge); **A** (DirectBoot) does not start it - the Fenrir's loader stops with "...failed at retry" before the disc's code runs (docs/53-54) |
| CD-R | reported working |
| SAROO | not working (the owner, 8 Dec); he will build a Saturn for it. V30 on SAROO (someone else's photographs, docs/50-51): the cart's data bad at the load and a crash in SAROO's save - V30 writes the Sega 4 MB cart's A-bus timing, which SAROO's own program avoids |

Needed with every one: the **4 MB RAM cart** (the owner's: an Action Replay with Pseudo Saturn Kai).
