#!/bin/sh
# late.sh <frames> <name> (docs/37): the built disc in Ymir's console model as a player uses it - the attract mode
# first, a coin at frame 11,700 (START) and the start a second on (A), the menu opened 12 s into the game (INFINITE LIVES, INVULNERABLE, MAXIMUM POWER,
# AUTOFIRE on), fire held from 12,900. Pictures at nine frames (shot_<frame>.ppm in the folder it is
# run in), pgrun.py's figures to <name>.txt: "pictures with no tile cell" must be 0. A new backup RAM file each time.
# 24,000 frames reach area 2. Env: OUT (the build's folder), BIOS.
PAD="11700-11705:S,11760-11765:A,12400-12445:S,12500-12503:D,12520-12523:D,12540-12543:D,12560-12563:D,12580-12583:D,12600-12603:R,12620-12623:D,12640-12643:R,12660-12663:D,12680-12683:R,12700-12703:D,12720-12723:R,12800-12804:B,12900-99999:A"
rm -f late_bup.bin
YMIR_BUP=$PWD/late_bup.bin YMIR_PAD="$PAD" YMIR_SHOT=12470,12790,13500,15000,16500,18000,20000,22000,23900 python3 $(dirname $0)/pgrun.py ${1:-24000} ${2:-late} > ${2:-late}.txt 2>&1
