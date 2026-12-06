# 34. V15 on the console: the cart's bits; no code in the cart

5 Dec 2026, evening. The owner ran V15 (docs/33) and sent two captures. It stopped in demo 1, 1,376 game frames in.
His direction after the report was read: **"don't put it on the cart"** - the program's code out of the cart; the cart
for graphics, read now and then as a game does, "better yet don't use the cart at all, just stream it from the CD".
The cart is an Action Replay 4 MB; it runs 4 MB games; there is no second one.

## 1. The stop: single bits of the cart

The report's first page: an address error on the master (vector 9) at `0248DF66`, in the cold code; the long there
read `C2094088`, the disc has `C2094008` - one bit. `MEM CHANGED` eight 64 KB blocks, the first `0248`, as V14's.

The second page (new in V15, the cart's 4 KB sums against those taken at the load):

| Block | Sum now less sum as loaded | Xor |
|---|---|---|
| 0248B000 | 00100020 | 00100000 |
| 024AB000 | FEBFFFA0 | 00000000 |
| 024CB000 | 00100000 | 00100000 |
| 024EB000 | FFE000A0 | 00000000 |
| 0258B000 | 00000010 | 00000010 |
| 025AB000 | FD5FFEC0 | 00000000 |
| 025CB000 | FFF00000 | 00100000 |
| 025EB000 | 00E000F0 | 00000010 |

Every change is bit 4 of a 16-bit word (bit 20 or bit 4 of a long), set in some words and cleared in others, tens of
words a block. The blocks: offsets `8B000` and `18B000` + 0, 20000, 40000, 60000 - the same address bits A12-A16 and
A19, any A17, A18, A20; all in the cart's lower half. The first is V14's first, though V14's code lay elsewhere: it
goes with the cart's places, not with what the program holds there. V15 has no write to the cart after the load.

**What it is, is not known**: the memory's cells losing a bit (the SCU's refresh kept from it by the way the program
uses the bus - both CPUs on it all the time, the slave waiting on VDP2; V15, with longer waits there, stopped sooner
than V14), or reads at fault. A test disc for it (`tools/carttest`: a pattern, read back idle and under A-bus / B-bus
load) was built and not sent: the owner's direction makes the question moot for the code.

What games do with the cart is keep graphics there; a bit of a picture wrong is not seen. The program ran its code
from it - 1.4 MB of functions, their tables, MAME's core for the fallback.

## 2. How much code runs when (`tools/game/fprof`)

The PC host on MAME's whole play (`glog2`: boot, all six areas, the ending; 66,444 vblanks), each translated function
marked for the 1,024-vblank windows (17 s) it ran in; sizes from the Saturn build (V15: 615 functions, 655 KB, in
RAM-H; 1,344, 1,425 KB, in the cart).

- 1,769 of 1,959 functions ran, 1,858 KB; 190 never (171 KB: other plays' - two players, no MAXIMUM POWER, the attract).
- In one window: at most 227 KB of the cart's functions and 390 KB of RAM-H's; 571 KB together.
- Over 1.1 minutes at most 772 KB, over 3.4 minutes 1,107 KB.
- The run cut where the sets change most (windows 12, 21, 30, 39, 49, 59 - near the areas' starts, **not yet the game's
  own stage numbers**): a part runs 493 to 947 KB. Functions in four or more of the seven parts: 598 KB, the largest
  part then 389 KB more; in three or more: 736 KB and 303 KB.

So a resident core and one block an area: about 1,000 KB of functions in memory at a time, against 655 KB of them in
RAM-H now. With them go their resume entries (181 KB for all), the tables (106 KB) and MAME's core (80 KB).

## 3. The room (estimates until measured)

- RAM-H: 644 KB for translated code beside the program, its data and the stack - as now.
- RAM-L, 1 MB: the V33's memory. Its RAM and the slave's tables there ~250 KB; the game ROM's image 747 KB, of which
  the translated code needs only what is read as data - **to be measured** (a read tap in MAME, or the host).
- VDP2 VRAM: G2.BIN and G3.BIN (161 KB of graphics data) can go to the cart; tables can live there, as the resume
  table does.

## 4. The plan (the owner: "go")

1. Measure: done for the functions (section 2); to do - the ROM bytes read as data, the areas' true boundaries (the
   game's stage number), the other logs (`glog3`-`glog7`) for what one play misses.
2. The split: a resident core; a block an area - functions, their resume entries and table rows - linked for one
   place in RAM-L, loaded from the CD at the area's start (the music is CD audio: a read in mid-area stops it).
3. A call to a function not in memory loads its block - a pause - and does not crash.
4. The cart: G.BIN, G2.BIN, G3.BIN. A changed bit there is a dot.
5. PC against MAME, Ymir, the console.
6. No cart at all: the graphics from the CD into the VDPs' memory an area at a time - after the numbers of step 1 for
   the graphics (`gfx_all*.txt` by area).

V15's other work stays (docs/33).

## 5. The measurements done: a block an area does not fit

(Later the same evening. `rtwork/fprof`: the six logs' `fprof_glog*.txt`, `areas.json`, `romdata.bin`, the host's
changed copy `ghost_p.cpp`.)

**The areas' boundaries**: the byte at E21D7 (0 = area 1 ... 5 = the last; the MD+FX project's finding), read each
frame of the play in MAME: area 2 from frame 12,712, area 3 21,070, area 4 30,118, area 5 39,890, area 6 50,404 to the
end at 66,642 - windows 12, 20, 29, 38, 48.

**The functions, all six logs** (`glog2`, `glog5` without MAXIMUM POWER, `glog6` two players - the same play's areas;
`glog3`, `glog4`, `glog7` - the attract mode and other plays): 1,816 of 1,959 functions run, 1,885 KB; 144 KB never.

| | Area 1 | 2 | 3 | 4 | 5 | 6 | attract etc. |
|---|---|---|---|---|---|---|---|
| Code run, KB | 885 | 778 | 892 | 1,138 | 1,111 | 1,249 | 1,149 |
| beyond a core of 728 KB (in 4+ areas) | 282 | 154 | 277 | 416 | 393 | 564 | 441 |
| beyond a core of 625 KB (in 5+ areas) | 345 | 194 | 334 | 513 | 486 | 627 | 536 |

So about 1,250 KB of functions in memory for the last area, whichever core. (Section 2's 947 KB was one log and a
guessed cut.) Half of all the code is called seldom - 458 KB of functions 100 times or fewer in the six logs' 66
minutes, 920 KB 1,000 times or fewer - but seldom is not never, and the fallback is 50-100 times slower.

**The ROM as data** (the host's `rb()` marks each ROM byte the translation reads; the fallback's reads apart): 371 KB
of the 747 KB are read as data - spread through the whole ROM, 27 to 47 KB in each 64 KB but the first: 510 KB in
256-byte pages, 644 KB in 4 KB pages. The translated code reads at `v33_mem` + the address: the image stays where it
is, and what code alone occupies is in pieces too small to hold a block.

**The sum**, for the last area: the program, its data and the slave's code ~364 KB; functions ~1,250; their resume
entries, the tables, MAME's core ~250; the ROM image 747; the V33's RAM and the slave's tables ~390: **~3.0 MB against
the 2 MB of work RAM**. A block an area from the CD does not fit, by about 1 MB.

**What fits**: the code in small relocatable pieces; in RAM the core and the pieces in use (at most 571 KB of
functions run in any 17 s, 772 KB in any minute); the pieces kept in the cart **as a store** - copied into RAM when
first needed, each with its checksum, a piece whose sum is wrong read again from the CD. Nothing runs from the cart
and nothing in it is trusted unchecked; no CD read in mid-area, so the CD audio plays on. It needs: shgen's functions
position-independent (calls through a resident table, long jumps PC-relative), a loader with a cache, and a hitch of
a few frames when a piece first comes in (a 100 KB piece from the cart: ~1.2 M cycles at 25 clocks a word).
With no cart at all the pieces would come from the CD in mid-area and the CD audio would stop each time.

The owner decides between these. Nothing is built.
