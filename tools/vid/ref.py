# ref.py - MAME's snapshots for the capture tools (docs/32): VID_REF="<frame list file>:<snapshot folder>,..." - each list
# is the MAME frames of that folder's pictures in order (tools/ymir's shots.lua: SHOTS=<list>, -snapshot_directory).
# VID_CROP="w:h:x:y" is the game's picture in the capture (the owner's 1920 x 1080 captures: 1314:1076:297:4 - 4.106
# capture pixels a pixel, 4.5 a line, the last line cut).
import os
def src():
    s = {}
    for part in os.environ.get('VID_REF', '').split(','):
        if not part: continue
        lst, d = part.split(':')
        for i, v in enumerate(open(lst).read().split(',')): s[int(v)] = '%s/%04d.png' % (d, i)
    return s
CROP = os.environ.get('VID_CROP', '1314:1076:297:4')
