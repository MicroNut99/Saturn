#!/usr/bin/env python3
"""flowfit.py <rom folder> <prefix> <blocks file> <pieces file> <core list> <out prefix> (docs/56): the ways of a
coverage fitted to a build's structure - its blocks and its subroutines as the build's store and core list have them
(read out of the V30 disc after the old workspace was lost). The new runs (every instruction on MAME's core) see ways
V30's coverage never had, and V30's had some the new runs did not take: a way that makes a block V30 did not have, or
a subroutine it did not have, is left out; a block or subroutine of V30's that no way makes gets one ("irq" for a
subroutine's start, a jump's way for a block). The instructions (.pcs) are kept as they are."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'v33'))
import xlat
rom_dir, pre, bf, pf, cf, out = sys.argv[1:7]
RES = dict(l.split() for l in open(sys.argv[7])) if len(sys.argv) > 7 else None   # (block -> the subroutine V30 resumes it in)
PSEUDO = set(l.strip() for l in open(sys.argv[8])) if len(sys.argv) > 8 else set()   # (V30's regions no call starts: last in its order)
rom = xlat.Rom(rom_dir)
def key(s): a, b = s.split(':'); return (int(a, 16), int(b, 16))
def k(c): return '%04x:%04x' % c
def fkey(n):          # F_<linear>_<ps> -> (ps, ip)
    _, lin, ps = n.split('_'); lin, ps = int(lin, 16), int(ps, 16); return (ps, (lin - (ps << 4)) & 0xffff)
pcs = [key(l.strip()) for l in open(pre + '.pcs') if l.strip()]
dec = {c: xlat.translate(rom, *c) for c in pcs}
B30 = set(key(l.split()[0]) for l in open(bf) if l.strip())
F30 = set(fkey(l.split()[0]) for l in open(pf) if l.strip()) | set(fkey(l.strip()) for l in open(cf) if l.strip())
def indcall(c):
    d = dec[c][0]
    if d.kind != 'ind' or d.op != 0xff: return False
    m = rom.m[(((c[0] << 4) + c[1]) & 0xfffff) + (1 if d.prefix is None else 2)]
    return (m >> 3) & 7 in (2, 3)
flow = []; drop = {'irq': 0, 'indcall': 0, 'block': 0}
for l in open(pre + '.flow'):
    a, b = l.split(); bk = key(b)
    if a in ('irq', 'start'):
        if bk in F30: flow.append((a, b))
        else: drop['irq'] += 1
        continue
    ak = key(a); d = dec.get(ak)
    if d is None: flow.append((a, b)); continue
    d = d[0]
    if indcall(ak) and bk not in F30: drop['indcall'] += 1; continue
    makes = d.kind != 'seq' or d.ip != bk[1] or ak[0] != bk[0]
    if d.kind == 'ret' and getattr(d, 'op', None) == 0xcf: makes = False    # (--no-iret-entries: the Saturn's build)
    if makes and bk not in B30: drop['block'] += 1; continue
    flow.append((a, b))
def entries(flow):
    entry = set()
    for a, b in flow:
        bk = key(b)
        if a in ('irq', 'start'): entry.add(bk); continue
        ak = key(a); d = dec.get(ak)
        if d is not None and d[0].kind == 'ret' and getattr(d[0], 'op', None) == 0xcf: continue
        if d is None or d[0].kind != 'seq' or d[0].ip != bk[1] or ak[0] != bk[0]: entry.add(bk)
    for c, (d, body) in dec.items():
        for t in d.targets:
            if t in dec: entry.add(t)
        if d.kind in ('jcc', 'call') and (c[0], d.ip) in dec: entry.add((c[0], d.ip))
    return entry
# (with V30's resume list: a way V30 cannot have had - an indirect jump, or a return past a call, that would put a block
# in a subroutine coming before the one V30 resumes it in: xlat's resume list takes the first subroutine holding a block)
drop['region'] = 0
if RES:
    ent = entries(flow) | B30
    blk = {}                                  # instruction -> its block's start
    for e in sorted(ent):
        if e not in dec: continue
        cur = e
        while True:
            blk[cur] = e; d = dec[cur][0]; nxt = (cur[0], d.ip)
            if d.kind != 'seq' or dec[cur][1] is None or nxt not in dec or nxt in ent: break
            cur = nxt
    def r30(c):          # (the order xlat takes them in: the subroutines by start, then the regions no call starts)
        f = RES.get(k(c))
        return None if f is None else (f in PSEUDO, fkey(f))
    ret_t = set(key(b) for a, b in flow if a not in ('irq', 'start') and key(a) in dec and dec[key(a)][0].kind == 'ret')
    bad_t = set()
    for c, (d, body) in dec.items():
        if d.kind != 'call' and not indcall(c): continue
        fa = r30(blk.get(c, c)); fall = (c[0], d.ip)
        for t in ret_t:
            if t[0] == fall[0] and fall[1] < t[1] <= fall[1] + 16 and t not in F30 and fa and r30(t) and r30(t) > fa: bad_t.add(t)
    nf = []
    for a, b in flow:
        if a not in ('irq', 'start') and key(a) in dec:
            ak, bk = key(a), key(b); d = dec[ak][0]
            if d.kind == 'ret' and bk in bad_t: drop['region'] += 1; continue
            if d.kind == 'ind' and not indcall(ak) and bk not in F30:
                fa = r30(blk.get(ak, ak))
                if fa and r30(bk) and r30(bk) > fa: drop['region'] += 1; continue
        nf.append((a, b))
    flow = nf
# the blocks these ways make (xlat.write_blocks' rule), and V30's that none makes
entry = set()
for a, b in flow:
    bk = key(b)
    if a in ('irq', 'start'): entry.add(bk); continue
    ak = key(a); d = dec.get(ak)
    if d is not None and d[0].kind == 'ret' and getattr(d[0], 'op', None) == 0xcf: continue
    if d is None or d[0].kind != 'seq' or d[0].ip != bk[1] or ak[0] != bk[0]: entry.add(bk)
for c, (d, body) in dec.items():
    for t in d.targets:
        if t in dec: entry.add(t)
    if d.kind in ('jcc', 'call') and (c[0], d.ip) in dec: entry.add((c[0], d.ip))
fent = set(key(b) for a, b in flow if a in ('irq', 'start'))
for c, (d, body) in dec.items():
    if d.kind == 'call': fent |= set(t for t in d.targets if t in dec)
for a, b in flow:
    if a not in ('irq', 'start') and key(a) in dec and indcall(key(a)): fent.add(key(b))
jmp = next(c for c in sorted(dec) if dec[c][0].kind == 'jmp')
add_f = add_b = 0
for f in sorted(F30):
    if f in dec and f not in fent: flow.append(('irq', k(f))); entry.add(f); add_f += 1
for b in sorted(B30):
    if b in dec and b not in entry: flow.append((k(jmp), k(b))); add_b += 1
# (V30's returns past a call that the new runs never saw: a block V30 resumes in the subroutine of a call just before
# it - within 16 bytes, xlat's alt_ret - and no return seen to it. An interrupt's return (IRET) as the way: it counts
# among the places returns went, makes no block (--no-iret-entries) and its own return places stay unknown)
add_r = 0
if RES:
    iret = next((c for c in sorted(dec) if dec[c][0].kind == 'ret' and getattr(dec[c][0], 'op', None) == 0xcf), None)
    ret_t = set(key(b) for a, b in flow if a not in ('irq', 'start') and key(a) in dec and dec[key(a)][0].kind == 'ret')
    ent = entry | B30
    blk = {}
    for e in sorted(ent):
        if e not in dec: continue
        cur = e
        while True:
            blk[cur] = e; d = dec[cur][0]; nxt = (cur[0], d.ip)
            if d.kind != 'seq' or dec[cur][1] is None or nxt not in dec or nxt in ent: break
            cur = nxt
    calls = [(c, (c[0], dec[c][0].ip)) for c in dec if dec[c][0].kind == 'call' or indcall(c)]
    def resume_now():        # xlat's resume list for these ways (func_info on the blocks write_blocks makes)
        tmp = out + '.tmp'
        open(tmp + '.flow', 'w').write(''.join('%s %s\n' % w for w in flow))
        en = entries(flow); blocks = {}
        for e in sorted(en):
            if e not in dec: continue
            cur = e; seq = []
            while True:
                d, body = dec[cur]; seq.append(cur); nxt = (cur[0], d.ip)
                if d.kind != 'seq' or body is None or nxt not in dec or nxt in en or len(seq) >= 64: break
                cur = nxt
            blocks[e] = (seq, [], True)
        fi = xlat.func_info(dec, blocks, tmp); os.remove(tmp + '.flow')
        res = {}
        for f in sorted(fi['fentry']) + fi['pseudo']:
            for x in fi['regions'][f]: res.setdefault(x, f)
        return res, set(fi['pseudo'])
    for it in range(4):
        res, ps_now = resume_now(); n0 = add_r
        for b in sorted(B30):
            if b in F30 or b not in dec or b not in res: continue
            rb = r30(b); fb = res[b]; ours = (fb in ps_now, fb)
            if rb is None or ours <= rb: continue          # (V30 has it in an earlier subroutine than ours: a way unseen)
            fs = [r30(blk.get(c, c)) for c, fall in calls if fall[0] == b[0] and fall[1] < b[1] <= fall[1] + 16]
            if rb in fs and all(f >= rb for f in fs if f) and b not in ret_t:
                flow.append((k(iret), k(b))); ret_t.add(b); add_r += 1
        if add_r == n0: break
extra = sorted(e for e in entry if e not in B30)
open(out + '.pcs', 'w').write(''.join(k(c) + '\n' for c in sorted(dec)))
open(out + '.flow', 'w').write(''.join('%s %s\n' % w for w in flow))
print('flowfit: %d ways kept (left out: %d irq, %d indirect calls, %d making blocks V30 lacks); added %d subroutine starts, '
      '%d block starts; blocks V30 lacks still made: %d %s; left out by the resume list: %d; returns past a call added: %d' % (len(flow) - add_f - add_b, drop['irq'], drop['indcall'], drop['block'],
      add_f, add_b, len(extra), ' '.join(k(e) for e in extra[:8]), drop['region'], add_r))
