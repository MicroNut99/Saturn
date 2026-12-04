#!/bin/sh
# picrun.sh [frames]: build the picture replay disc and run it in Ymir; pictures in rtwork/pic_ymir/snap_*.ppm
set -e
cd /home/claude/saturn/tools/pictest && sh build.sh /home/claude/ext/jo /home/claude/rtwork/pictest_cd > /dev/null
M=/home/claude/saturn/tools/pictest/out/game.map
S=$(grep -E "pic_snap$" $M | awk '{print $1}'); T=$(grep -E "pic_stat$" $M | awk '{print $1}')
cd /home/claude/rtwork/pic_ymir && rm -f snap_*.ppm
YMIR_SNAP=$S,/home/claude/rtwork/pic_ymir/snap /home/claude/rtwork/ymir/ymir_run2 /mnt/user-data/attachments/2d82e537-4a9b-575d-9a86-5648432adec0/26300627-Bios_Saturn_1.01a_U_.bin /home/claude/saturn/tools/pictest/out/game.cue ${1:-2500} last.ppm $T 16 stat.txt --cart 2>&1 | grep "ymir_run:"
tail -4 stat.txt; ls snap_*.ppm 2>/dev/null | wc -l
