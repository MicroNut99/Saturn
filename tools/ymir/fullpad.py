#!/usr/bin/env python3
# fullpad.py [last frame] (docs/37): a YMIR_PAD for the whole game without a person - a coin (START) at 3,000, the start (A) a second on, the menu at
# 3,400 (the three cheats and AUTOFIRE on), then tools/m1/play_inputs.lua's play: fire held, the force 2 s in 10, the
# stick swept. In Ymir's console model the ship goes through all six areas and the ending by ~frame 75,000.
import sys
E = int(sys.argv[1]) if len(sys.argv) > 1 else 82000
sp = ["3000-3005:S", "3060-3065:A", "3400-3445:S"]; t = 3500        # (START: a coin; A: the start - docs/40)
for k in "DDDDDRDRDRDR": sp.append("%d-%d:%s" % (t, t + 3, k)); t += 20
sp += ["3800-3804:B", "3900-%d:A" % E]
for f in range(3900 - 3900 % 600, E, 600):
    if f + 119 >= 3900: sp.append("%d-%d:B" % (max(3900, f), f + 119))
for f in range(3900 - 3900 % 180, E, 180):
    ph = (f // 180) % 4
    if ph == 0: sp.append("%d-%d:U" % (max(3900, f), f + 179))
    if ph == 2: sp.append("%d-%d:D" % (max(3900, f), f + 179))
for f in range(3900 - 3900 % 60, E, 60): sp.append("%d-%d:%s" % (max(3900, f), f + 59, 'L' if (f // 60) % 8 == 7 else 'R'))
print(','.join(sp))
