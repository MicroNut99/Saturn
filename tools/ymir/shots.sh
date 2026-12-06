#!/bin/sh
# shots.sh <frames> <dir> <shots csv> (docs/33): the built disc (tools/game/sat/out) in Ymir's console model, pictures
# at the frames named into <dir> (shot_<frame>.ppm) - then shotcmp.py <dir> <frames...> against MAME's
D=$2; mkdir -p $D; cd $D
T=$(grep -A1 "\.bss\.gm_stat" /home/claude/saturn/tools/game/sat/out/game.map | grep -o "0x0*60[0-9a-f]*" | head -1)
YMIR_SHOT=$3 YMIR_T="6000000-7ffffff:9:1,200000-3fffff:59:1,2000000-4ffffff:106:1" timeout 2500 /home/claude/rtwork/ymir/ymir_run3 /mnt/user-data/attachments/2d82e537-4a9b-575d-9a86-5648432adec0/26300627-Bios_Saturn_1.01a_U_.bin /home/claude/saturn/tools/game/sat/out/game.cue $1 last.ppm $T 16 stat.txt --cart 2>&1 | grep ymir_run | tail -1
