# 23 - the code a losing game runs: game build V6 (4 Dec 2026)

Step 1's MAME run (`play_inputs.lua`) fires from the start (which skips the two-ship intro) and plays with the cheats on
(never dies). The coverage the translation was made from (`game2`) therefore lacked the intro, the death, CONTINUE and
GAME OVER. On the Saturn that code ran on MAME's core in C: in Ymir (console model, a game lost without cheats) the
fallback ran **691,619** V33 instructions, the master's spare time in play 25 %; `GM_FBLOG` (`glue.c`) showed where -
0000:47E3-4828, ~19,000 entries, and calls from 3000:1824 / 183C running the continue screen's frames on the core.

## 1. Two more MAME logs (`gamelog.lua`, `PLAY=rtwork/mref/cs.lua`: a coin at 600, START at 700, nothing else)

| log | frames | what |
|---|---|---|
| `glog3` | 3,000 | the intro, Area 1's start |
| `glog4` | 14,000 | the ship dies three times, CONTINUE counts down, GAME OVER, the attract mode again |

`ghost` (`NOPOKE=1`: no play_inputs cheats) runs them, `COVOUT` gives the code the coverage lacked: 59 instructions in
`glog3`, 1,649 in `glog4`. All of `glog4`'s would make the cold code too big for the cart (0x1C684C), so `FBCOUNT`
picked those run 100 times or more: 630 instructions, 99.4 % of the new code's runs.

## 2. Results

- `game2e` = game2 + glog3's + glog4's often-run code: 29,625 instructions.
- The PC check equals MAME on all three logs: the whole run (154,762 of 154,762 interrupts, 0 vectors, reads or writes
  off, 27 transient raster states), `glog3` (0 states off), `glog4` (1 transient).
- The cart: the cold code 0x1B67C8 bytes; G.BIN moved up to 0x025B8000 (it ends 0x027F7D54, 684 bytes before the hash
  keys). **The cart is full**: anything more needs the hash keys elsewhere (VDP1 VRAM 0x70800-0x7FFFF is free).
- Ymir, the same losing game: the fallback **691,619 -> 83,840** instructions, the master's spare time **25 % -> 48 %**.

## 3. Kit

`S:\!\Saturn\work_claude\game_v6\` (`game.cue` / `game.bin` with the songs). Everything of V5 (docs/22) and this. The
loading screen still says V5 (the title line was not changed).
