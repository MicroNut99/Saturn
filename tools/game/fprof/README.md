# fprof: which translated functions run when (docs/34)

The PC host (`ghost`, docs/17) built with the translation compiled `-finstrument-functions` and `prof.c` linked in:
every function entered is marked for the 1,024-vblank window it ran in (`ghost_frame`, set by the host at each vblank:
one line added to a copy of `ghost.cpp` - `ghost_frame = (unsigned)n8;` after `n8++`, and its `extern "C"` declaration).

```
python3 tools/v33/xlat.py <roms> gen.c <coverage prefix> --blocks --idle 3000:078c,3000:070c --ss e000 --exit-dead --open <open.txt>
gcc -O1 -finstrument-functions -DV33_HOST_AT -Itools/v33 -c gen.c;  gcc -O2 -c tools/game/fprof/prof.c
... the rest as ghost_build.sh ...;  FPROF=fprof.txt ./ghost <roms> <gamelog folder>
```

`fprof.txt`: a line a function - its address in the host (less the load base: `nm ghost`), calls, one digit a window.
The sizes are the Saturn build's (`game.nm`: a function's labels `.bNN_F_<addr>_<seg>`, to the next function's first).
The run of 5 Dec 2026 (`glog2`, the whole play, 66,444 vblanks) is in `rtwork/fprof`.
