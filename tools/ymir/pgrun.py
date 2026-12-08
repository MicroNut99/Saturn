#!/usr/bin/env python3
# pgrun.py <frames> [name] - the built game disc (tools/game/sat/out) run in Ymir's console model: the game's speed by
# 64 blanks (main.c gm_speed_hist), the paged code's counts (pg.c pg_stat). Env: YMIR_RUN (tools/ymir's runner), BIOS,
# YMIR_T (the memory timings; the console model by default), OUT (the build's folder), PAD etc. as ymir_run takes them.
import os, re, subprocess, sys
frames = sys.argv[1] if len(sys.argv) > 1 else '3000'; name = sys.argv[2] if len(sys.argv) > 2 else 'last'
out = os.environ.get('OUT', os.path.join(os.path.dirname(os.path.abspath(__file__)), '../game/sat/out'))
nm = os.environ.get('NM', '/opt/toolchains/sega/sh-elf/bin/sh-elf-nm')
sym = {}
for l in subprocess.check_output([nm, '-S', out + '/game.elf']).decode().split('\n'):
    p = l.split()
    if len(p) == 4 and p[3] in ('_gm_stat', '_pg_stat', '_gm_speed_hist', '_gm_load_hist', '_gm_gc_hist', '_gm_speed_n', '_gm_logic', '_gm_speed_min', '_gm_repairs', '_gm_far_reads', '_gm_disc_reads', '_gm_repair_bad', '_gm_cell_stat', '_gm_fallbacks', '_gm_fb_long', '_gm_cheat_n', '_gm_conv_hist', '_gm_snd_log', '_gm_snd_logn', '_gm_snd_stat', '_gm_snd_hz', '_gm_slow_log', '_gm_slow_n', '_gm_ysp', '_gm_fbl', '_gm_lprof', '_gm_larea', '_gm_ltl', '_gm_ltl_ar', '_gm_spr_n', '_gm_spr_sn', '_gm_spr_t', '_gm_spr_ready'): sym[p[3]] = (int(p[0], 16), int(p[1], 16))
lo = min(a for a, n in sym.values()); hi = max(a + n for a, n in sym.values())
env = dict(os.environ); env.setdefault('YMIR_T', '6000000-7ffffff:9:1,200000-3fffff:59:1,2000000-4ffffff:106:1')
st = 'stat_%s.txt' % name
r = subprocess.run([os.environ.get('YMIR_RUN', '/home/claude/rtwork/ymir/ymir_run3'), os.environ['BIOS'], out + '/game.cue', frames, name + '.ppm', '0x%08x' % lo, str((hi - lo + 3) // 4), st, '--cart'], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
v = [int(l.split()[1], 16) for l in open(st)]
W = lambda s, i=0: v[(sym[s][0] - lo) // 4 + i]
g = lambda i: W('_gm_stat', i)
n = W('_gm_speed_n'); hist = []
for i in range(min(n, 1024)): w = W('_gm_speed_hist', i // 4); hist.append(w >> (24 - 8 * (i % 4)) & 255)
logic = W('_gm_logic')
print('vblanks %d  the game\'s frames %d (%.1f a second)  pictures %d  frames given %d  fallback %d  PS:IP %08x' % (g(8), logic, 60.0 * logic / max(1, g(8)), g(1), g(9), g(10), g(11)))
if hist:
    hs = sorted(hist); print('by 64 blanks (%d spans): least %d, the lowest tenth under %d, median %d; spans under 50: %d, under 40: %d' % (len(hist), hs[0], hs[len(hs) // 10], hs[len(hs) // 2], sum(1 for h in hist if h < 50), sum(1 for h in hist if h < 40)))
    B = lambda s, i: W(s, i // 4) >> (24 - 8 * (i % 4)) & 255
    print(' '.join('%d' % h for h in hist))
    print('KB of pieces loaded in each:', ' '.join('%d' % B('_gm_load_hist', i) for i in range(len(hist))))
    print('the cache gone through:', ' '.join('%d' % B('_gm_gc_hist', i) for i in range(len(hist))))
names = 'loads bytes soft gc dropped moved pins ticks reread repair rblocks high size pinned far'.split()
print('pg: ' + '  '.join('%s %d' % (a, W('_pg_stat', i)) for i, a in enumerate(names)) + '  repairs %d  far reads %d' % (W('_gm_repairs'), W('_gm_far_reads')) + ('  repairs bad %d  read from the disc into RAM %d' % (W('_gm_repair_bad'), W('_gm_disc_reads')) if '_gm_disc_reads' in sym else ''))
if '_gm_cell_stat' in sym: print('cells: pictures with no tile cell %d, no sprite cell %d; rows of unseen names let go %d; most new tile cells in a picture %d; fallback %d, longest %d; frames with cheats poked %d' % (W('_gm_cell_stat', 0), W('_gm_cell_stat', 1), W('_gm_cell_stat', 2), W('_gm_cell_stat', 3), W('_gm_fallbacks'), W('_gm_fb_long'), W('_gm_cheat_n')))
if '_gm_cell_stat' in sym and sym['_gm_cell_stat'][1] >= 24: print('rows changed with no write counted (vbad) %d; reads of a cell\'s source made again %d, cells from a source not its sum\'s %d' % (W('_gm_cell_stat', 4), W('_gm_cell_stat', 5) >> 16, W('_gm_cell_stat', 5) & 0xffff))
if '_gm_conv_hist' in sym: print('the slave: pictures by the conversion\'s time, steps of 32,768 cycles (a frame is ~13.6): ' + ' '.join(str(W('_gm_conv_hist', i)) for i in range(16)) + '; frames with no picture taken %d; the longest %d k cycles; convert %d k cycles a picture, upload %d k' % (W('_gm_conv_hist', 16), W('_gm_conv_hist', 17) // 1000, g(5) * 128 // max(1, g(1)) // 1000, g(15) * 128 // max(1, g(1)) // 1000))
if '_gm_ysp' in sym: print('sprite pictures made while the layers were (docs/40): %d, shown %d; blanks found too late %d; passes with any %d' % (W('_gm_ysp', 0), W('_gm_ysp', 1), W('_gm_ysp', 2), W('_gm_ysp', 3)))
if '_gm_fbl' in sym:      # (EXTRA=-DGM_FBLOG: where the fallback was entered - PS:IP, times, instructions on the core)
    fb = sorted(((W('_gm_fbl', 3 * i + 2), W('_gm_fbl', 3 * i + 1), W('_gm_fbl', 3 * i)) for i in range(256) if W('_gm_fbl', 3 * i + 1)), reverse=True)
    print('fallback entries (%d places): ' % len(fb) + '  '.join('%04x:%04x x%d %d ins' % (a >> 16, a & 0xffff, n, ins) for ins, n, a in fb[:16]))
if '_gm_lprof' in sym:    # (EXTRA="-DSC_LPROF -DLPROF_FROM=n": the slave's time a picture by part from blank n, cycles a picture)
    n = max(W('_gm_lprof', 0), 1); L = lambda i: W('_gm_lprof', i) * 128 // n
    print('slave a picture from LPROF_FROM (%d pictures): all %d k (convert to the list), upload %d k, layers %d k' % (n, L(1) // 1000, L(2) // 1000, L(3) // 1000))
    print('  (docs/49) sprite lists the slave made itself: %d of %d pictures' % (W('_gm_lprof', 41), n))
    for l in range(4): print('  NBG%d changed entries %.1f a picture, new tile cells %.1f, %d k making them (to the next entry)' % (l, W('_gm_lprof', 42 + 4 * l) / n, W('_gm_lprof', 43 + 4 * l) / n, L(44 + 4 * l) // 1000))
    print('  before it (the sprite copy and the rest): %d k' % (L(40) // 1000))
    print('  sprites: the list %d k, cells and commands %d k, VDP1 list and the rest %d k; commands %d' % (L(36) // 1000, L(37) // 1000, L(38) // 1000, L(39)))
    if (sym['_gm_lprof'][1] >= 62 * 4) and any(W('_gm_lprof', 58 + i) for i in range(4)):
        print('  a changed name (SC_DBGN, all layers): the old let go %d k, the cell found %d k, the name word %d k, put %d k' % tuple(L(58 + i) // 1000 for i in (0, 1, 3, 2)))
    for l in range(4): print('  NBG%d: lines %d k, names %d k, purge %d k; rows needed %.1f, gone through %.1f, entries %.1f, in those rows %d k' % (l, L(4 + 4 * l) // 1000, L(5 + 4 * l) // 1000, L(6 + 4 * l) // 1000, W('_gm_lprof', 20 + 4 * l) / n, W('_gm_lprof', 21 + 4 * l) / n, W('_gm_lprof', 22 + 4 * l) / n, L(23 + 4 * l) // 1000))
if '_gm_larea' in sym:    # (docs/45: the slave's whole cycle a picture by the game's area byte, in play; and by 600 blanks)
    for a in range(8):
        n = W('_gm_larea', 3 * a)
        if n: print('area byte %d in play: %d pictures, the slave %d k cycles a picture, %.1f %% over a frame' % (a, n, W('_gm_larea', 3 * a + 1) * 128 // n // 1000, 100.0 * W('_gm_larea', 3 * a + 2) / n))
    tl = []
    for b in range(160):
        n = W('_gm_ltl', 2 * b)
        if n:
            ar = W('_gm_ltl_ar', b // 4) >> (8 * (3 - (b & 3))) & 0xff
            tl.append('%d:%s%d %dk' % (b * 600, 'P' if ar & 0x10 else '', ar & 7, W('_gm_ltl', 2 * b + 1) * 128 // n // 1000))
    print('by 600 blanks (blank:[P in play]area slave-k): ' + ' '.join(tl))
if '_gm_snd_log' in sym:
    n = W('_gm_snd_logn', 0); b = b''.join(W('_gm_snd_log', i).to_bytes(4, 'big') for i in range(512))[:min(n, 2048)]
    open('snd_%s.txt' % name, 'w').write(' '.join('%02x' % x for x in b) + '\n')
    print('sound: %d commands sent (snd_%s.txt); the slave took %d, effects played %d, songs started %d' % (n, name, W('_gm_snd_stat', 0), W('_gm_snd_stat', 1), W('_gm_snd_stat', 2)))
if os.environ.get('SPARE_FROM'): print('the master in its wait loops from blank %s on: %d k cycles in all (gm_spare; build with -DGM_SPARE_FROM=)' % (os.environ['SPARE_FROM'], g(6) * 128 // 1000))
if '_gm_spr_n' in sym: n = W('_gm_spr_n'); print('sprite lists (docs/49): %d made by the master (%d k cycles each), %d by the slave, %d in all' % (n, W('_gm_spr_t') * 128 // max(1, n) // 1000, W('_gm_spr_sn'), W('_gm_spr_ready')))
if '_gm_snd_hz' in sym: print('sound clock: %d Hz at the load, the slave\'s last count %d, counts off by over a tenth %d, its least %d' % (W('_gm_snd_hz', 0), W('_gm_snd_hz', 1), W('_gm_snd_hz', 2), W('_gm_snd_hz', 3)))
if '_gm_slow_n' in sym:
    n = W('_gm_slow_n', 0)
    print('pictures over 400,000 cycles: %d (the first 160 - blank: k cycles, new tile cells, new sprite cells)' % n)
    L = lambda i, k: W('_gm_slow_log', 12 * i + k)
    print(' | '.join('%d: %dk tiles %d sprites %d rows %d+%d entries %d changed %d purged %d' % (L(i, 0), L(i, 1) // 1000, L(i, 2) >> 16, L(i, 2) & 0xffff, L(i, 3) >> 16, L(i, 3) & 0xffff, L(i, 4) >> 16, L(i, 4) & 0xffff, L(i, 5)) + ' layers %d %d %d %d k, sprites %d k' % tuple(L(i, 6 + j) // 1000 for j in range(5)) for i in range(min(n, 160))))
