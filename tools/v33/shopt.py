"""shopt.py - shgen.py's code made shorter after it is written (R-Type Leo Saturn, docs/37): a function's items
(shgen.py's Asm: instructions, labels, literals, branches) gone through with the liveness of the scratch registers
r0-r4 and T over the function's whole flow.

  - an instruction that only makes a value nobody reads is taken out (a copy kept for flags that are dead, a flag
    word made and never tested);
  - a value made in a scratch register and then moved to a V33 register (mov rT,rV, rT dead after) is made in the V33
    register: the instructions from the value's start to the move are renamed, the move goes. "mov rV,rT; shlr rT;
    mov rT,rV" becomes "shlr rV".

What is not known here is taken the careful way: an instruction not in the table reads every scratch register and
T; a call reads them all; a jump out of the function leaves them all live. V33 registers (r7-r14), the bases (r5,
r6), r15, GBR, PR are never touched: an instruction that writes one of them stays.
SHGEN_PLAIN=1 or SHGEN_NOOPT=1: not done."""
import re

TR = ('r0', 'r1', 'r2', 'r3', 'r4')
ALL = frozenset(TR + ('T',))
REG = re.compile(r'\br(1[0-5]|[0-9])\b')
RN = ('r2', 'r3', 'r4')                     # the scratch registers a value may be moved out of (r0, r1 have forms of their own)
ALU2 = ('add', 'sub', 'and', 'or', 'xor')
UN2 = ('neg', 'not', 'extu.b', 'extu.w', 'exts.b', 'exts.w', 'swap.b', 'swap.w')
SH1T = ('shll', 'shlr', 'shar', 'shal', 'rotl', 'rotr', 'dt')
SH1 = ('shll2', 'shlr2', 'shll8', 'shlr8', 'shll16', 'shlr16')
CMP2 = ('cmp/eq', 'cmp/hs', 'cmp/ge', 'cmp/hi', 'cmp/gt', 'tst')
DELAYED = ('jsr', 'bsr', 'jmp', 'rts', 'braf', 'bsrf', 'rte', 'bt/s', 'bf/s', 'bra')

def parse(text):
    t = text if '\t' in text else text.replace(' ', '\t', 1)
    m, _, ops = t.partition('\t')
    return m, ops

def split2(ops):
    """the two operands (a comma inside brackets is not the split)"""
    d = 0
    for i, c in enumerate(ops):
        if c == '(': d += 1
        elif c == ')': d -= 1
        elif c == ',' and d == 0: return ops[:i], ops[i + 1:]
    return ops, ''

class Info:
    __slots__ = ('use', 'defs', 'udef', 'pure', 'known', 'regs')
    def __init__(self, use=(), defs=(), pure=False, known=True, regs=()):
        self.regs = tuple(regs)
        self.use = frozenset(x for x in use if x in ALL); self.defs = frozenset(x for x in defs if x in ALL)
        self.udef = any(x not in ALL for x in defs)      # (writes a register that is not scratch)
        self.pure = pure and not self.udef; self.known = known

BARRIER = Info(use=ALL, known=False)

def info(text):
    m, ops = parse(text)
    R = ['r' + x for x in REG.findall(ops)]
    if m == 'nop' or m.startswith('.word'): return Info()
    if m == 'mov':
        a, b = split2(ops)
        if a.startswith('#'): return Info((), (b,), True, regs=R)
        return Info((a,), (b,), True, regs=R)
    if m in ('mov.b', 'mov.w', 'mov.l'):
        a, b = split2(ops)
        if 'gbr' in ops:
            if b.startswith('@'): return Info(('r0',), (), regs=R)
            return Info((), ('r0',), regs=R)
        if b.startswith('@'):                    # a store
            dr = ['r' + x for x in REG.findall(b)]
            return Info(R, dr[:1] if b.startswith('@-') else (), regs=R)
        sr = ['r' + x for x in REG.findall(a)]
        return Info(sr, [b] + (sr[:1] if '+' in a else []), regs=R)
    if m in ALU2:
        a, b = split2(ops)
        if a.startswith('#'): return Info((b,), (b,), True, regs=R)
        return Info((a, b), (b,), True, regs=R)
    if m in UN2:
        a, b = split2(ops); return Info((a,), (b,), True, regs=R)
    if m in SH1T: return Info((ops,), (ops, 'T'), True, regs=R)
    if m in SH1: return Info((ops,), (ops,), True, regs=R)
    if m in ('rotcl', 'rotcr'): return Info((ops, 'T'), (ops, 'T'), True, regs=R)
    if m in CMP2:
        a, b = split2(ops)
        if a.startswith('#'): return Info((b,), ('T',), True, regs=R)
        return Info((a, b), ('T',), True, regs=R)
    if m in ('cmp/pl', 'cmp/pz'): return Info((ops,), ('T',), True, regs=R)
    if m == 'movt': return Info(('T',), (ops,), True, regs=R)
    if m in ('sett', 'clrt'): return Info((), ('T',), True)
    if m in ('addc', 'subc', 'negc'):
        a, b = split2(ops); return Info((a, b, 'T'), (b, 'T'), True, regs=R)
    if m == 'mulu.w': return Info(R, (), regs=R)
    if m == 'sts':
        a, b = split2(ops); return Info((), (b,), regs=R)
    if m == 'stc' and ops.startswith('gbr,'): return Info((), (split2(ops)[1],), regs=R)
    if m == 'lds': return Info(R, (), regs=R)
    if m in ('sts.l', 'lds.l') and 'pr' in ops and 'r15' in ops: return Info((), (), regs=R)
    return BARRIER

def optimise(items, name=''):
    items = list(items)
    for _ in range(12):
        live_out, slot = liveness(items, name)
        items, c1 = dce(items, live_out, slot)
        if c1: continue
        items, c2 = retarget(items, live_out, slot)
        if c2: continue
        items, c3 = forward(items, live_out, slot)
        if not c3: break
    return items

RET_LIVE = frozenset(('r0', 'T'))
def liveness(items, name=''):
    """the scratch registers and T live after each item. What leaves a function (not the shared tails, 'SH', whose
    routines take and give values in them): a return - lds.l @r15+,pr / rts - gives r0 (the IP) and T (unwinding) and
    nothing else; a jump out - the exit to the dispatcher, a tail call - gives nothing: gen_ex and a function's entry
    read none of them. Any other rts (a routine inside the function, the builds that are not --paged) leaves all."""
    n = len(items)
    lab = {it[1]: i for i, it in enumerate(items) if it[0] == 'lab'}
    use = [frozenset()] * n; defs = [frozenset()] * n; succ = [None] * n; slot = [None] * n
    for i, it in enumerate(items):
        k = it[0]; nx = [i + 1] if i + 1 < n else ['X']
        if k in ('lab', 'pool'): succ[i] = nx
        elif k == 'lit':
            defs[i] = frozenset((it[1],)) & ALL; succ[i] = nx
        elif k == 'br': use[i] = frozenset(('T',)); succ[i] = nx + [lab.get(it[2], 'X')]
        elif k == 'bra': succ[i] = [lab.get(it[1], 'X')]
        else:
            m, ops = parse(it[1])
            if m in DELAYED:
                R = frozenset('r' + x for x in REG.findall(ops)) & ALL
                succ[i] = nx
                if m in ('jsr', 'bsr', 'bsrf'): use[i] = R; sl = ('call',)
                elif m in ('bt/s', 'bf/s'): use[i] = frozenset(('T',)); sl = ('br', lab.get(ops.strip(), 'X'))
                elif m == 'bra': sl = ('jump', lab.get(ops.strip(), 'X'))
                elif name == 'SH' or m not in ('jmp', 'rts'): use[i] = R; sl = ('exit', ALL)
                elif m == 'jmp': use[i] = R; sl = ('exit', frozenset())
                else:
                    pv = items[i - 1] if i else None
                    fr = pv is not None and pv[0] == 'i' and parse(pv[1]) == ('lds.l', '@r15+,pr')
                    sl = ('exit', RET_LIVE if fr else ALL)
                if i + 1 < n: slot[i + 1] = sl
            elif m in ('bt', 'bf'): use[i] = frozenset(('T',)); succ[i] = nx + [lab.get(ops.strip(), 'X')]
            else:
                f = info(it[1]); use[i] = f.use; defs[i] = f.defs; succ[i] = nx
    live_in = [frozenset()] * n; live_out = [frozenset()] * n
    changed = True
    while changed:
        changed = False
        for i in range(n - 1, -1, -1):
            sl = slot[i]
            if sl is not None and sl[0] == 'call': o = ALL
            elif sl is not None and sl[0] == 'exit': o = sl[1]
            else:
                ss = succ[i]
                if sl is not None and sl[0] == 'br': ss = ss + [sl[1]]
                elif sl is not None and sl[0] == 'jump': ss = [sl[1]]
                o = frozenset()
                for s in ss: o = o | (ALL if s == 'X' else live_in[s])
            v = use[i] | (o - defs[i])
            if o != live_out[i] or v != live_in[i]: live_out[i] = o; live_in[i] = v; changed = True
    return live_out, slot

def dce(items, live_out, slot):
    out = []; ch = False
    for i, it in enumerate(items):
        if slot[i] is None:
            if it[0] == 'lit' and it[1] in ALL and it[1] not in live_out[i]: ch = True; continue
            if it[0] == 'i':
                m, _ = parse(it[1])
                if m not in DELAYED and m not in ('bt', 'bf'):
                    f = info(it[1])
                    if f.pure and f.defs and not (f.defs & live_out[i]): ch = True; continue
        out.append(it)
    return out, ch

def rename(text, a, b): return re.sub(r'\b%s\b' % a, b, text)

def retarget(items, live_out, slot):
    """mov rT,rV with rT dead after: the value made in rV from where it starts (every such place of one pass whose
    stretches do not meet; the liveness is the pass's own - a rename only takes scratch uses away)"""
    n = len(items); rep = {}; drop = set(); last_end = -1
    for e in range(n):
        it = items[e]
        if it[0] != 'i' or slot[e] is not None: continue
        m, ops = parse(it[1])
        if m != 'mov': continue
        a, b = split2(ops)
        if a not in RN or b in ALL or not REG.fullmatch(b) or b == 'r15' or a in live_out[e]: continue
        rT, rV = a, b
        j = e - 1; d = None
        while j > last_end and e - j <= 14:
            x = items[j]
            if slot[j] is not None: break
            if x[0] == 'lit':
                if x[1] == rV: break
                if x[1] == rT: d = j; break
                j -= 1; continue
            if x[0] != 'i': break
            mm, oo = parse(x[1])
            if mm in DELAYED or mm in ('bt', 'bf') or mm.startswith('.word'): break
            f = info(x[1])
            if not f.known: break
            if rV in f.regs:
                if mm == 'mov' and oo == '%s,%s' % (rV, rT): d = j     # (the value's start is rV itself)
                break
            if rT in f.defs and rT not in f.use: d = j; break
            j -= 1
        if d is None: continue
        for k in range(d, e):
            x = items[k]
            if x[0] == 'lit': rep[k] = ('lit', rV if x[1] == rT else x[1], x[2])
            else:
                t = rename(x[1], rT, rV)
                mm, oo = parse(t)
                if mm == 'mov' and oo == '%s,%s' % (rV, rV): drop.add(k)
                else: rep[k] = ('i', t)
        drop.add(e); last_end = e
    if not drop and not rep: return items, False
    return [rep.get(k, x) for k, x in enumerate(items) if k not in drop], True

def forward(items, live_out, slot):
    """mov rX,rT, then rT only read until it is dead: the readers take rX, the copy goes ("mov r8,r2; mov r2,r0"
    becomes "mov r8,r0"). rX is not written before rT is dead - or by the last reader itself."""
    n = len(items); rep = {}; drop = set(); last_end = -1
    for i in range(n):
        it = items[i]
        if i <= last_end or it[0] != 'i' or slot[i] is not None: continue
        m, ops = parse(it[1])
        if m != 'mov': continue
        rX, rT = split2(ops)
        if rT not in RN or not REG.fullmatch(rX) or rX == rT: continue
        if rT not in live_out[i]: continue          # (dead already: dce's)
        j = i + 1; ok = False; ren = []
        while j < n and j - i <= 10:
            x = items[j]
            if x[0] != 'i' or slot[j] is not None: break
            mm, oo = parse(x[1])
            if mm in DELAYED or mm in ('bt', 'bf') or mm.startswith('.word'): break
            f = info(x[1])
            if not f.known or rT in f.defs: break
            if rT in f.regs: ren.append(j)
            dead = rT not in live_out[j]
            a, b = split2(oo)
            wx = (rX in f.defs) or (rX not in ALL and f.udef and rX in f.regs and writes(mm, oo, rX))
            if wx and not dead: break
            if dead: ok = True; break
            j += 1
        if not ok or not ren: continue
        for k in ren: rep[k] = ('i', rename(items[k][1], rT, rX))
        drop.add(i); last_end = j
    if not drop: return items, False
    return [rep.get(k, x) for k, x in enumerate(items) if k not in drop], True

def writes(m, ops, r):
    """does the instruction write register r (any register, the table's forms)"""
    a, b = split2(ops)
    if m in ('mov.b', 'mov.w', 'mov.l'):
        if b.startswith('@'): return b.startswith('@-') and r in ['r' + x for x in REG.findall(b)][:1]
        return b == r or ('+' in a and r in ['r' + x for x in REG.findall(a)][:1])
    if m in CMP2 or m in ('cmp/pl', 'cmp/pz', 'lds', 'mulu.w', 'sts.l', 'lds.l', 'nop', 'sett', 'clrt'): return False
    if b: return b == r
    return a == r
