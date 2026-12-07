#!/usr/bin/env python3
"""shgen.py - R-Type Leo's V33 subroutines straight to SH-2 assembly (R-Type Leo Saturn, docs/12).

xlat.py's C, compiled by gcc, keeps the V33's registers in a struct in memory and works out every flag a function
might need. Here each V33 instruction becomes SH-2 instructions directly:
- the eight V33 registers live in SH-2 registers the whole time (AW CW DW BW SP BP IX = r8-r14, IY = r7), zero
  extended; r6 holds v33_mem, r5 v33_mem + 0xE0000 (SS is a constant, xlat --ss); GBR points at the state struct
  (segments, their bases s<<4 in sb[], IP, the flags as MAME keeps them, IF/TF/DF, the interrupt hold);
- a flag is worked out only where something can read it (xlat's liveness, per instruction), and a compare or test
  followed by its conditional jump becomes one SH-2 compare and branch;
- the rest of the state stays in the struct; C (the dispatcher, the interrupt entry, an instruction done in C) sees
  the registers there: the generated code stores and loads them around such calls (a "sync").

The functions keep xlat's structure: the same regions of blocks, interrupt points, calls checked on return, exits to
the dispatcher (v33_unwind), resume at any block (v33_resume) - so the checker (xcheck SHF=) holds the SH-2 build
against the PC build at every interrupt. An instruction not done here is a C function of its own (S_<linear>, the
translation's C, the registers synced around it); a function with something not done here stays C (gcc).

  shgen.py <rom folder> <out prefix> <trace prefix> --idle 3000:078c --ss e000 [--count] [--cfuncs <list>]

writes <out>.s (the functions), <out>_c.c (the C: stubs, the functions left in C, the tables) and <out>_x.c (xlat's
whole C, for reference). The generated files come from the game's ROM: never committed.
"""
import sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xlat

VR = ['r8', 'r9', 'r10', 'r11', 'r12', 'r13', 'r14', 'r7']     # AW CW DW BW SP BP IX IY
AW, CW, DW, BW, SP, BP, IX, IY = range(8)
MEMSS, MEM = 'r5', 'r6'
SEGN = ['DS1', 'PS', 'SS', 'DS0']
O = dict(w=0, s=32, ip=48, S=52, A=56, O=60, Z=64, C=68, P=72, TF=76, IF=77, DF=78, MF=79, NI=80, IP=81, sb=84, IC=100, ST=104, IA=108, IC2=112, ST2=116)
FLAGS = ['C', 'O', 'A', 'S', 'Z', 'P']

def s8(v): return v - 256 if v & 0x80 else v
def s16(v): return v - 65536 if v & 0x8000 else v

class Unsupported(Exception):
    pass

# ---------------------------------------------------------------------------------------------------- the decoder
class Reg:
    def __init__(self, i, w): self.i, self.w = i, w      # w: word register i (0-7), else byte register i (GB numbering)
class Mem:
    def __init__(self, seg, regs, disp, w): self.seg, self.regs, self.disp, self.w = seg, regs, disp, w
class Imm:
    def __init__(self, v): self.v = v
BREG = [0, 2, 4, 6, 1, 3, 5, 7]

class Ins:
    """one V33 instruction, decoded: op, w, operands"""
    def __init__(self, rom, ps, ip):
        self.rom, self.ps, self.ip0, self.ip = rom, ps, ip, ip
        self.prefix = None; self.rep = None
    def fetch(self):
        b = self.rom.m[((self.ps << 4) + self.ip) & 0xfffff]; self.ip = (self.ip + 1) & 0xffff; return b
    def fetchw(self):
        lo = self.fetch(); return lo | (self.fetch() << 8)
    def ea(self, modrm, w):
        mod, rm = modrm >> 6, modrm & 7
        if mod == 3: return Reg(rm if w else BREG[rm], w)
        base = {0: ([BW, IX], 3), 1: ([BW, IY], 3), 2: ([BP, IX], 2), 3: ([BP, IY], 2), 4: ([IX], 3), 5: ([IY], 3), 6: ([BP], 2), 7: ([BW], 3)}
        if mod == 0 and rm == 6: regs, seg, disp = [], 3, self.fetchw()
        else:
            regs, seg = base[rm]; disp = 0
            if mod == 1: disp = s8(self.fetch()) & 0xffff
            elif mod == 2: disp = self.fetchw()
        if self.prefix is not None: seg = self.prefix
        return Mem(seg, regs, disp, w)
    def regop(self, modrm, w):
        r = (modrm >> 3) & 7
        return Reg(r if w else BREG[r], w)
    def decode(self):
        op = self.fetch()
        while op in (0x26, 0x2e, 0x36, 0x3e):
            self.prefix = {0x26: 0, 0x2e: 1, 0x36: 2, 0x3e: 3}[op]; op = self.fetch()
        self.op = op
        ALU = ['add', 'or', 'adc', 'sbb', 'and', 'sub', 'xor', 'cmp']
        if op < 0x40 and (op & 7) < 6:
            i, f = op >> 3, op & 7; w = f & 1
            if f < 4:
                m = self.fetch(); a, b = self.ea(m, w), self.regop(m, w)
                d, s = (a, b) if f < 2 else (b, a)
            else:
                d = Reg(0, w); s = Imm(self.fetchw() if w else self.fetch())
            return ('alu', ALU[i], w, d, s)
        if op in (0x06, 0x0e, 0x16, 0x1e): return ('pushseg', (op >> 3) & 3)
        if op in (0x07, 0x1f): return ('popseg', (op >> 3) & 3)
        if 0x40 <= op < 0x50: return ('incdec', 'inc' if op < 0x48 else 'dec', 1, Reg(op & 7, 1))
        if 0x50 <= op < 0x58: return ('push', Reg(op & 7, 1))
        if 0x58 <= op < 0x60: return ('pop', Reg(op & 7, 1))
        if op == 0x68: return ('push', Imm(self.fetchw()))
        if op == 0x6a: return ('push', Imm(s8(self.fetch()) & 0xffff))
        if 0x70 <= op < 0x80:
            d = s8(self.fetch()); return ('jcc', op & 15, (self.ip + d) & 0xffff)
        if op in (0x80, 0x81, 0x82, 0x83):
            m = self.fetch(); w = op & 1; d = self.ea(m, w)
            if op == 0x80: v = self.fetch()
            elif op == 0x81: v = self.fetchw()
            elif op == 0x82: v = s8(self.fetch()) & 0xff
            else: v = s8(self.fetch()) & 0xffff
            return ('alu', ALU[(m >> 3) & 7], w, d, Imm(v))
        if op in (0x84, 0x85):
            m = self.fetch(); w = op & 1; return ('alu', 'test', w, self.ea(m, w), self.regop(m, w))
        if op in (0x86, 0x87):
            m = self.fetch(); w = op & 1; return ('xchg', w, self.ea(m, w), self.regop(m, w))
        if op in (0x88, 0x89):
            m = self.fetch(); w = op & 1; return ('mov', w, self.ea(m, w), self.regop(m, w))
        if op in (0x8a, 0x8b):
            m = self.fetch(); w = op & 1; return ('mov', w, self.regop(m, w), self.ea(m, w))
        if op == 0x8c:
            m = self.fetch(); r = (m >> 3) & 7
            if r > 3: raise Unsupported('8c')
            return ('movfromseg', self.ea(m, 1), r)
        if op == 0x8d:
            m = self.fetch()
            if m >= 0xc0: raise Unsupported('lea reg')
            return ('lea', self.regop(m, 1), self.ea(m, 1))
        if op == 0x8e:
            m = self.fetch(); r = (m >> 3) & 7
            if r in (0, 3): return ('movtoseg', r, self.ea(m, 1))
            raise Unsupported('8e')
        if op == 0x8f:
            m = self.fetch(); return ('pop', self.ea(m, 1))
        if op == 0x90: return ('nop',)
        if 0x91 <= op <= 0x97: return ('xchg', 1, Reg(op & 7, 1), Reg(0, 1))
        if op == 0x98: return ('cbw',)
        if op == 0x99: return ('cwd',)
        if op == 0x9a:
            off = self.fetchw(); seg = self.fetchw(); return ('callfar', seg, off)
        if op in (0xa0, 0xa1, 0xa2, 0xa3):
            a = self.fetchw(); w = op & 1; m = Mem(3 if self.prefix is None else self.prefix, [], a, w)
            return ('mov', w, Reg(0, w), m) if op < 0xa2 else ('mov', w, m, Reg(0, w))
        if op in (0xa8, 0xa9):
            w = op & 1; return ('alu', 'test', w, Reg(0, w), Imm(self.fetchw() if w else self.fetch()))
        if op in (0xa4, 0xa5, 0xaa, 0xab, 0xac, 0xad): return ('str', op, None)
        if 0xb0 <= op < 0xb8: return ('mov', 0, Reg(BREG[op & 7], 0), Imm(self.fetch()))
        if 0xb8 <= op < 0xc0: return ('mov', 1, Reg(op & 7, 1), Imm(self.fetchw()))
        if op in (0xc0, 0xc1, 0xd0, 0xd1, 0xd2, 0xd3):
            m = self.fetch(); w = op & 1; i = (m >> 3) & 7; d = self.ea(m, w)
            if op in (0xd0, 0xd1): c = 1
            elif op in (0xc0, 0xc1): c = self.fetch()
            else: c = 'cl'
            if i not in (0, 1, 4, 5, 7): raise Unsupported('shift %d' % i)
            if c == 'cl': raise Unsupported('shift cl')
            if c != 1 and i in (0, 1): raise Unsupported('rot n')
            return ('shift', ['rol', 'ror', 'rcl', 'rcr', 'shl', 'shr', 'shla', 'sar'][i], w, d, c)
        if op == 0xc2: return ('ret', self.fetchw())
        if op == 0xc3: return ('ret', 0)
        if op in (0xc4, 0xc5):
            m = self.fetch()
            if m >= 0xc0: raise Unsupported('les reg')
            return ('lptr', 0 if op == 0xc4 else 3, self.regop(m, 1), self.ea(m, 1))
        if op in (0xc6, 0xc7):
            m = self.fetch(); w = op & 1; d = self.ea(m, w)
            return ('mov', w, d, Imm(self.fetchw() if w else self.fetch()))
        if op == 0xc9: return ('leave',)
        if op in (0xca, 0xcb): return ('retf', self.fetchw() if op == 0xca else 0)
        if op == 0xcf: return ('iret',)
        if op in (0xe0, 0xe1, 0xe2, 0xe3):
            d = s8(self.fetch()); return ('loop', op, (self.ip + d) & 0xffff)
        if op in (0xe4, 0xe5, 0xe6, 0xe7):
            return ('io', op, self.fetch())
        if op in (0xec, 0xed, 0xee, 0xef): return ('io', op, None)
        if op == 0xe8:
            d = s16(self.fetchw()); return ('call', (self.ip + d) & 0xffff)
        if op == 0xe9:
            d = s16(self.fetchw()); return ('jmp', (self.ip + d) & 0xffff)
        if op == 0xea:
            off = self.fetchw(); seg = self.fetchw(); return ('jmpfar', seg, off)
        if op == 0xeb:
            d = s8(self.fetch()); return ('jmp', (self.ip + d) & 0xffff)
        if op in (0xf2, 0xf3):
            nxt = self.fetch()
            while nxt in (0x26, 0x2e, 0x36, 0x3e):
                self.prefix = {0x26: 0, 0x2e: 1, 0x36: 2, 0x3e: 3}[nxt]; nxt = self.fetch()
            if nxt in (0xa4, 0xa5, 0xaa, 0xab) and op == 0xf3: return ('str', nxt, 'rep')
            if nxt in (0xa6, 0xa7, 0xae, 0xaf): return ('strcmp', nxt, 'repne' if op == 0xf2 else 'repe')
            raise Unsupported('rep %02x' % nxt)
        if op in (0xa6, 0xa7, 0xae, 0xaf): return ('strcmp', op, None)
        if op == 0x9c: return ('pushf',)
        if op == 0x9d: return ('popf',)
        if op == 0xf5: return ('cmc',)
        if op == 0xf8: return ('clc',)
        if op == 0xf9: return ('stc',)
        if op == 0xfa: return ('setif', 0)
        if op == 0xfb: return ('setif', 1)
        if op == 0xfc: return ('setdf', 0)
        if op == 0xfd: return ('setdf', 1)
        if op in (0xf6, 0xf7):
            m = self.fetch(); w = op & 1; i = (m >> 3) & 7; d = self.ea(m, w)
            if i == 0: return ('alu', 'test', w, d, Imm(self.fetchw() if w else self.fetch()))
            if i == 2: return ('not', w, d)
            if i == 3: return ('neg', w, d)
            if i == 4 and w: return ('mulu', d)
            raise Unsupported('grp3 %d' % i)
        if op == 0xfe:
            m = self.fetch(); i = (m >> 3) & 7
            if i > 1: raise Unsupported('fe')
            return ('incdec', 'inc' if i == 0 else 'dec', 0, self.ea(m, 0))
        if op == 0xff:
            m = self.fetch(); i = (m >> 3) & 7
            if i in (0, 1): return ('incdec', 'inc' if i == 0 else 'dec', 1, self.ea(m, 1))
            if i == 2: return ('callind', self.ea(m, 1))
            if i == 3 and m < 0xc0: return ('callfarind', self.ea(m, 1))
            if i == 4: return ('jmpind', self.ea(m, 1))
            if i == 6: return ('push', self.ea(m, 1))
            raise Unsupported('ff /%d' % i)
        raise Unsupported('%02x' % op)

def decode(rom, ps, ip):
    d = Ins(rom, ps, ip)
    try: ir = d.decode()
    except Unsupported as u: return None, str(u)
    return ir, d

# ------------------------------------------------------------------------------------------------ the assembler
class Asm:
    """a function's SH-2 code as items; layout() places the literal pools and lengthens the far branches"""
    def __init__(self): self.items = []; self.n = 0
    def I(self, *ts):
        for t in ts: self.items.append(('i', t))
    def lab(self, l): self.items.append(('lab', l))
    def lit(self, reg, v): self.items.append(('lit', reg, v))        # mov.l #v, reg (a literal in a pool)
    def br(self, c, l): self.items.append(('br', c, l))              # bt / bf to l (lengthened if far)
    def bra(self, l): self.items.append(('bra', l))                  # bra l; nop (or a jump through r0 if far)
    def jsr(self, sym): self.lit('r1', sym); self.I('jsr @r1', 'nop')
    def pool(self): self.items.append(('pool',))
    ncat = [0]
    def cat(self, c):                # (SHGEN_CAT=1: a symbol where each kind of code starts, for a profile by kind)
        if os.environ.get('SHGEN_CAT') and c != 'entry': Asm.ncat[0] += 1; self.items.append(('lab', 'Q_%s_%d' % (c, Asm.ncat[0])))                     # a place a pool may go (after a jump)
    sfx = ''
    def new(self, p='l'): self.n += 1; return '.%s%d%s' % (p, self.n, Asm.sfx)

LAYOUT_REL = {}      # (function -> its literals that are addresses inside it)
def layout(items, name):
    """the final text: pools within reach of their uses, branches within reach of their targets"""
    if not os.environ.get('SHGEN_PLAIN') and not os.environ.get('SHGEN_NOOPT'):
        import shopt; items = shopt.optimise(items, name)       # (docs/37: dead scratch values out, values made where they go)
    far = set()          # indexes of branch items made long
    while True:
        addr = 0; pos = {}; out_addr = []; pend = []; pools = []   # (item index, address)
        def size(it, i):
            k = it[0]
            if k == 'i' or k == 'lit': return 2
            if k == 'br': return 8 if i in far else 2
            if k == 'bra': return 8 if i in far else 4
            return 0
        lits = {}
        plan = []        # (kind, ...) of the output: ('item', i) / ('pool', [values], skip)
        first_use = None; cur = []
        def flush(skip):
            nonlocal addr, first_use, cur
            if not cur: return
            if skip: addr += 4
            addr = (addr + 3) & ~3
            plan.append(('pool', list(cur), skip)); addr += 4 * len(cur); cur = []; first_use = None
        for i, it in enumerate(items):
            if it[0] == 'pool': flush(False); continue
            if it[0] == 'lab': pos[it[1]] = addr; plan.append(('item', i)); continue
            n = size(it, i)
            prev = items[i - 1] if i else None      # (never between a jump and its delay slot)
            slot = prev is not None and prev[0] == 'i' and prev[1].split('\t')[0] in ('jsr', 'jmp', 'bra', 'rts', 'bsr', 'braf', 'bsrf', 'bt/s', 'bf/s')
            if it[0] == 'i' and it[1].startswith('.word'): slot = True     # (a call's data words stay with its jsr: gen_bad, docs/37)
            if first_use is not None and not slot and addr + n + 4 * len(cur) + 16 - first_use > 600: flush(True)
            if it[0] == 'lit' or (it[0] in ('br', 'bra') and i in far):
                if first_use is None: first_use = addr
                v = it[2] if it[0] == 'lit' else it[-1]
                cur.append((i, v))
            plan.append(('item', i)); out_addr.append((i, addr)); addr += n
        flush(True)
        # (the pools' places: a literal at most 1020 bytes after its use, checked above with room to spare)
        addrs = dict(out_addr); nf = set(far)
        for i, a in out_addr:
            it = items[i]
            if it[0] == 'br' and i not in far:
                t = pos[it[2]]
                if not -3000 <= t - (a + 4) <= 3000: nf.add(i)   # (nearer: the assembler lengthens a bt / bf itself)
            if it[0] == 'bra' and i not in far:
                t = pos[it[1]]
                if not -3000 <= t - (a + 4) <= 3000: nf.add(i)
        if nf == far: break
        far = nf
    # the text
    # (docs/37, for the store's room and the cache: a pool holds a value once - the uses of an equal literal share its
    # long; and a near bra takes the instruction before it into its delay slot, where that is a plain one: not a
    # branch, not in a delay slot itself, not PC-relative, no label between. SHGEN_PLAIN=1: neither, as up to V17)
    plain = bool(os.environ.get('SHGEN_PLAIN'))
    alias = {}
    if not plain and not os.environ.get('SHGEN_NODEDUP'):
        for p in plan:
            if p[0] != 'pool': continue
            seen = {}
            for i, v in p[1]:
                if v in seen: alias[i] = seen[v]
                else: seen[v] = i
    NOFILL = ('jsr', 'jmp', 'bra', 'rts', 'bsr', 'braf', 'bsrf', 'bt/s', 'bf/s', 'bt', 'bf', 'rte', 'mova', 'trapa', 'sleep')
    def fillable(o):
        if plain or os.environ.get('SHGEN_NOFILL') or not o or not o[-1].startswith('\t') or o[-1].startswith('\t.'): return False
        t = o[-1].split()                 # (some emitters write "jsr @r1" with a space)
        if t[0] in NOFILL or '.lp' in o[-1] or 'pc' in o[-1].lower(): return False
        if len(o) >= 2 and o[-2].startswith('\t') and o[-2].split()[0] in NOFILL[:9]: return False   # (itself a delay slot)
        return True
    out = []; lit_lab = {}; npool = [0]; rel = LAYOUT_REL.setdefault(name, [])
    for p in plan:
        if p[0] == 'pool':
            vals, skip = p[1], p[2]
            npool[0] += 1; sk = '.ps%s_%d' % (name, npool[0])
            if skip: out += ['\tbra\t%s' % sk, '\tnop']
            out.append('\t.align\t2')
            for i, v in vals:
                if i in alias: continue
                out.append('.lp%s_%d:\t.long\t%s' % (name, i, v if isinstance(v, str) else '0x%08x' % (v & 0xffffffff)))
                if isinstance(v, str) and v.startswith('.'): rel.append('.lp%s_%d' % (name, i))
            if skip: out.append('%s:' % sk)
            continue
        i = p[1]; it = items[i]; k = it[0]; li = alias.get(i, i)
        if k == 'lab': out.append('%s:' % it[1])
        elif k == 'i': out.append('\t' + it[1])
        elif k == 'lit': out.append('\tmov.l\t.lp%s_%d,%s' % (name, li, it[1]))
        elif k == 'br':
            if i in far:      # bt l -> bf over; mov.l .lp,r0... (r0 is free at every far branch: see the emitter)
                inv = 'bf' if it[1] == 'bt' else 'bt'
                sk = '.bs%s_%d' % (name, i)
                out += ['\t%s\t%s' % (inv, sk), '\tmov.l\t.lp%s_%d,r0' % (name, li), '\tjmp\t@r0', '\tnop', '%s:' % sk]
            else: out.append('\t%s\t%s' % (it[1], it[2]))
        elif k == 'bra':
            if i in far: out += ['\tmov.l\t.lp%s_%d,r0' % (name, li), '\tjmp\t@r0', '\tnop']
            elif fillable(out): last = out.pop(); out += ['\tbra\t%s' % it[1], last]
            else: out += ['\tbra\t%s' % it[1], '\tnop']
    return out

# ------------------------------------------------------------------------------------------- the code generator
class Gen:
    nic = 0; icdata = []
    def __init__(self, an, args):
        self.an = an; self.count = args.get('count'); self.dec = an['dec']; self.use = an['use']; self.count2 = args.get('count2')
        self.stubs = {}          # linear -> (ps, ip, next ip, body) : an instruction done in C
        self.ea_par = None       # (the parity of the address in r0 from ea(), when known: rd_mem / wr_mem skip the test)
        self.nowrap = not args.get('wrap')   # (a register + a small displacement never past 64 KB: docs/13; --wrap: cleaned)
    # ---- helpers on the current function's Asm (self.a)
    def ld_g(self, f, reg, sz='l'):      # a state field into reg (through r0)
        self.a.I('mov.%s\t@(%d,gbr),r0' % (sz, O[f] if isinstance(f, str) else f))
        if sz == 'b': self.a.I('extu.b\tr0,r0')
        if sz == 'w': self.a.I('extu.w\tr0,r0')
        if reg != 'r0': self.a.I('mov\tr0,%s' % reg)
    def st_g(self, f, sz='l'):           # r0 into a state field
        self.a.I('mov.%s\tr0,@(%d,gbr)' % (sz, O[f] if isinstance(f, str) else f))
    def imm(self, reg, v, w=1):          # a zero-extended constant
        v &= 0xffff if w else 0xff
        if v <= 127: self.a.I('mov\t#%d,%s' % (v, reg))
        else: self.a.lit(reg, v)
    # (--paged: the struct's address from GBR and v33_unwind a byte of the struct, at GBR + 82 - no literal read for
    # either: a literal is a line of the code's memory that is seldom in the cache, docs/35)
    def base_r1(self):
        if self.shared: self.a.I('stc\tgbr,r1')
        else: self.a.lit('r1', '_v33')
    def unw_ld(self):                    # r0 = v33_unwind
        if self.shared: self.a.I('mov.b\t@(82,gbr),r0')
        else: self.a.lit('r1', '_v33_unwind'); self.a.I('mov.b\t@r1,r0')
    def sync_out(self):                  # the registers into the struct (for C)
        self.clean_all()
        self.base_r1()
        for i in range(8): self.a.I('mov.l\t%s,@(%d,r1)' % (VR[i], 4 * i))
    def sync_in(self):                   # the registers back from the struct, the bases again
        self.base_r1()
        for i in range(8): self.a.I('mov.l\t@(%d,r1),%s' % (4 * i, VR[i]))
        self.a.jsr('_gen_bases')         # (sb[], r5, r6: a short routine)
    def light_out(self): self.clean_all(); self.base_r1(); self.a.I('mov.l\tr7,@(28,r1)')
    def light_in(self):
        a = self.a; self.base_r1(); a.I('mov.l\t@(28,r1),r7'); a.lit(MEMSS, '_gen_ssb')
        a.I('mov.l\t@(%d,gbr),r0' % (O['sb'] + 12), 'mov\t%s,%s' % (MEMSS, MEM), 'add\tr0,%s' % MEM)   # (r6 = r5 + DS0's sb)
    def ccall(self, sym, light=False):   # a C function: the registers synced around it
        if light: self.light_out(); self.a.jsr(sym); self.light_in()
        else: self.sync_out(); self.a.jsr(sym); self.sync_in()
    # ---- registers whose upper half may not be zero (a 16-bit value in the low half: loaded by mov.w, or added to)
    def clean(self, r):
        if r in self.dirty: self.a.I('extu.w\t%s,%s' % (r, r)); self.dirty.discard(r)
    def clean_all(self):
        for r in sorted(self.dirty): self.a.I('extu.w\t%s,%s' % (r, r))
        self.dirty = set()
    # ---- operands
    def ea(self, m):
        """the address of m in r0, with the base register to use it with (r0's parity is the address's):
        SS: r0 = offset, base r5 (v33_mem + 0xE0000); DS0: r0 = offset, base r6 (v33_mem + DS0 << 4);
        DS1 / PS: r0 = sb[seg] + offset (sb = seg << 4 - 0xE0000), base r5"""
        a = self.a
        d = m.disp
        self.ea_par = d & 1 if not m.regs else None     # (r0's parity, when known: the bases are even)
        if m.seg in (2, 3):
            base = MEMSS if m.seg == 2 else MEM
            if not m.regs:
                self.imm('r0', d)
                return base
            r = VR[m.regs[0]]
            a.I('%s\t%s,r0' % ('extu.w' if r in self.dirty and len(m.regs) == 1 and not d else 'mov', r))
            if len(m.regs) > 1: a.I('add\t%s,r0' % VR[m.regs[1]])
            if d:
                if -128 <= s16(d) <= 127: a.I('add\t#%d,r0' % s16(d))
                else: a.lit('r1', d); a.I('add\tr1,r0')
            if len(m.regs) > 1 or (d and not (-128 <= s16(d) <= 127 and r not in self.dirty and self.nowrap)): a.I('extu.w\tr0,r0')
            return base
        if not m.regs:
            a.I('mov.l\t@(%d,gbr),r0' % (O['sb'] + 4 * m.seg))
            if d:
                if d <= 127: a.I('add\t#%d,r0' % d)
                else: a.lit('r1', d); a.I('add\tr1,r0')
            return MEMSS
        r = VR[m.regs[0]]
        a.I('%s\t%s,r1' % ('extu.w' if r in self.dirty and len(m.regs) == 1 and not d else 'mov', r))
        if len(m.regs) > 1: a.I('add\t%s,r1' % VR[m.regs[1]])
        if d:
            if -128 <= s16(d) <= 127: a.I('add\t#%d,r1' % s16(d))
            else: a.lit('r0', d); a.I('add\tr0,r1')
        if len(m.regs) > 1 or (d and not (-128 <= s16(d) <= 127 and r not in self.dirty and self.nowrap)): a.I('extu.w\tr1,r1')
        a.I('mov.l\t@(%d,gbr),r0' % (O['sb'] + 4 * m.seg), 'add\tr1,r0')
        return MEMSS
    def rd_mem(self, base, w, dst, lazy=False, sx=False, keep=True):
        """a read at r0 (kept; a byte read: r0 ^ 1 after it unless keep) into dst (not r0, r1); lazy: a word left
        sign-extended (dst marked dirty); sx: a word sign-extended (for a compare with a sign-extended constant)"""
        a = self.a
        if not w:
            a.I('xor\t#1,r0', 'mov.b\t@(r0,%s),%s' % (base, dst))
            if keep: a.I('xor\t#1,r0')
            a.I('extu.b\t%s,%s' % (dst, dst)); return
        par = self.ea_par; self.ea_par = None
        if par == 1:      # (odd for sure: the two bytes, inline)
            a.I('add\t#-1,r0', 'mov.b\t@(r0,%s),%s' % (base, dst), 'extu.b\t%s,%s' % (dst, dst), 'add\t#3,r0',
                'mov.l\tr1,@-r15', 'mov.b\t@(r0,%s),r1' % base, 'shll8\tr1', 'or\tr1,%s' % dst, '%s\t%s,%s' % ('exts.w' if sx else 'extu.w', dst, dst),
                'mov.l\t@r15+,r1', 'add\t#-2,r0'); self.dirty.discard(dst); self.ea_par = 1; return
        odd = a.new('o'); back = a.new('b')
        if par is None: a.I('tst\t#1,r0'); a.br('bf', odd)
        a.I('mov.w\t@(r0,%s),%s' % (base, dst))
        if sx: pass
        elif lazy: self.dirty.add(dst)
        else: a.I('extu.w\t%s,%s' % (dst, dst)); self.dirty.discard(dst)
        self.ea_par = par
        if par == 0: return
        a.lab(back)
        self.cold.append([('lab', odd)] + [('i', t) for t in (
            'add\t#-1,r0', 'mov.b\t@(r0,%s),%s' % (base, dst), 'extu.b\t%s,%s' % (dst, dst), 'add\t#3,r0',
            'mov.l\tr1,@-r15', 'mov.b\t@(r0,%s),r1' % base, 'shll8\tr1', 'or\tr1,%s' % dst, '%s\t%s,%s' % ('exts.w' if sx else 'extu.w', dst, dst),
            'mov.l\t@r15+,r1', 'add\t#-2,r0')] + [('bra', back)])
        # (an odd word: low byte at a, high at a + 1 - each byte at its address ^ 1)
    def wr_mem(self, base, w, src):
        """a write of src (not r0, r1) at r0 (kept)"""
        self.wr_mem1(base, w, src)
        if getattr(self, 'vsite', False): self.vbump(base)
        if getattr(self, 'psite', False): self.pbump(base)
    def pbump(self, base):
        """after a write by an instruction that writes the palette (--psites, docs/28): gm_pgen raised if it fell in
        0xF8800-0xF8FFF; r0 and the flags kept"""
        a = self.a; skip = a.new('p')
        a.I('stc.l\tsr,@-r15', 'mov.l\tr1,@-r15', 'mov.l\tr2,@-r15', 'mov\tr0,r2', 'add\t%s,r2' % base)
        a.lit('r1', '_v33_mem+0xf8800'); a.I('sub\tr1,r2'); a.lit('r1', 0x800); a.I('cmp/hs\tr1,r2'); a.br('bt', skip)
        a.lit('r1', '_gm_pgen'); a.I('mov.l\t@r1,r2', 'add\t#1,r2', 'mov.l\tr2,@r1')
        a.lab(skip)
        a.I('mov.l\t@r15+,r2', 'mov.l\t@r15+,r1', 'ldc.l\t@r15+,sr')
    def vbump(self, base):
        """after a write by an instruction that writes the M92's VRAM (--vsites, docs/27): the write's 256-byte row's count
        in gm_vgen[] raised, after the write (the slave reads the count before the row). r0 (the address) and the flags kept."""
        a = self.a; skip = a.new('v')
        # (the host address is r0 + the base register; the V33's, that less v33_mem - page E's own array lies far outside)
        a.I('stc.l\tsr,@-r15', 'mov.l\tr1,@-r15', 'mov.l\tr2,@-r15', 'mov\tr0,r2', 'add\t%s,r2' % base)
        a.lit('r1', '_v33_mem+0xd0000'); a.I('sub\tr1,r2'); a.lit('r1', 0x10000); a.I('cmp/hs\tr1,r2'); a.br('bt', skip)
        # (docs/42: first the count of the write's 32 bytes - 8 entries of the row - in gm_vblk[], a byte each; then the row's)
        a.I('mov.l\tr2,@-r15', 'shlr2\tr2', 'shlr2\tr2', 'shlr\tr2'); a.lit('r1', '_gm_vblk'); a.I('add\tr1,r2', 'mov.b\t@r2,r1', 'add\t#1,r1', 'mov.b\tr1,@r2', 'mov.l\t@r15+,r2')
        a.I('shlr8\tr2', 'shll2\tr2'); a.lit('r1', '_gm_vgen'); a.I('add\tr1,r2', 'mov.l\t@r2,r1', 'add\t#1,r1', 'mov.l\tr1,@r2')
        a.lab(skip)
        a.I('mov.l\t@r15+,r2', 'mov.l\t@r15+,r1', 'ldc.l\t@r15+,sr')
    def wr_mem1(self, base, w, src):
        a = self.a
        if not w:
            a.I('xor\t#1,r0', 'mov.b\t%s,@(r0,%s)' % (src, base), 'xor\t#1,r0'); return
        par = self.ea_par
        if par == 1:
            a.I('add\t#-1,r0', 'mov.b\t%s,@(r0,%s)' % (src, base), 'add\t#3,r0', 'mov.l\tr1,@-r15', 'mov\t%s,r1' % src,
                'shlr8\tr1', 'mov.b\tr1,@(r0,%s)' % base, 'mov.l\t@r15+,r1', 'add\t#-2,r0'); return
        if par == 0: a.I('mov.w\t%s,@(r0,%s)' % (src, base)); return
        odd = a.new('o'); back = a.new('b')
        a.I('tst\t#1,r0'); a.br('bf', odd)
        a.I('mov.w\t%s,@(r0,%s)' % (src, base))
        a.lab(back)
        self.cold.append([('lab', odd)] + [('i', t) for t in (
            'add\t#-1,r0', 'mov.b\t%s,@(r0,%s)' % (src, base), 'add\t#3,r0', 'mov.l\tr1,@-r15', 'mov\t%s,r1' % src,
            'shlr8\tr1', 'mov.b\tr1,@(r0,%s)' % base, 'mov.l\t@r15+,r1', 'add\t#-2,r0')] + [('bra', back)])
    def get(self, o, dst, keep=True):
        """operand o's value (zero-extended) into dst; returns the register that holds it (a word register itself
        when it is one). A memory operand leaves its address in r0 and returns (reg, base)."""
        a = self.a
        if isinstance(o, Imm): self.imm(dst, o.v, 1); return dst, None
        if isinstance(o, Reg):
            if o.w: self.clean(VR[o.i]); return VR[o.i], None
            r = VR[o.i >> 1]
            if o.i & 1: a.I('swap.b\t%s,%s' % (r, dst), 'extu.b\t%s,%s' % (dst, dst))
            else: a.I('extu.b\t%s,%s' % (r, dst))
            return dst, None
        b = self.ea(o); self.rd_mem(b, o.w, dst, keep=keep); return dst, b
    def put(self, o, src, base=None, clob=False):
        """src (zero-extended, not r0; r1 only for a memory operand) into operand o; a memory operand: its address in r0 (base given) or worked out"""
        a = self.a
        if isinstance(o, Reg):
            if o.w:
                if VR[o.i] != src: a.I('mov\t%s,%s' % (src, VR[o.i]))
                if src in self.dirty and VR[o.i] != src: self.dirty.add(VR[o.i])
                elif VR[o.i] != src: self.dirty.discard(VR[o.i])
                return
            r = VR[o.i >> 1]
            if o.i & 1:
                if clob and src in ('r2', 'r3', 'r4'): a.I('shll8\t%s' % src, 'extu.b\t%s,%s' % (r, r), 'or\t%s,%s' % (src, r))
                else: a.I('mov\t%s,r0' % src, 'shll8\tr0', 'extu.b\t%s,%s' % (r, r), 'or\tr0,%s' % r)
                self.dirty.discard(r)
            else: a.I('shlr8\t%s' % r, 'shll8\t%s' % r, 'or\t%s,%s' % (src, r))
            return
        if base is None: base = self.ea(o)
        self.wr_mem(base, o.w, src)
    # ---- the flags into the struct (only those in fl): from the result and the operands
    def flags_szp(self, fl, res, w):
        if not fl & {'S', 'Z', 'P'}: return
        self.a.I('%s\t%s,r0' % ('exts.w' if w else 'exts.b', res))
        for f in 'SZP':
            if f in fl: self.st_g(f)
    def flags_arith(self, fl, kind, w, d, s, res):
        """add / sub (s includes a carry in): MAME's ADD / SUB macros. res: the untruncated result"""
        a = self.a
        if 'C' in fl:
            a.I('mov\t%s,r0' % res, 'shlr8\tr0' if not w else 'shlr16\tr0')    # (nonzero: a carry or a borrow)
            self.st_g('C')
        if 'O' in fl:
            if kind == 'add': a.I('mov\t%s,r0' % res, 'xor\t%s,r0' % s, 'mov\t%s,r1' % res, 'xor\t%s,r1' % d, 'and\tr1,r0')
            else: a.I('mov\t%s,r0' % d, 'xor\t%s,r0' % s, 'mov\t%s,r1' % d, 'xor\t%s,r1' % res, 'and\tr1,r0')
            a.I('shll16\tr0')
            if not w: a.I('shll8\tr0')
            a.I('shll\tr0', 'movt\tr0'); self.st_g('O')
        if 'A' in fl:
            a.I('mov\t%s,r0' % res, 'xor\t%s,r0' % s, 'xor\t%s,r0' % d, 'and\t#16,r0'); self.st_g('A')
        self.flags_szp(fl, res, w)
    def flags_zero(self, fl, names):
        if not fl & set(names): return
        self.a.I('mov\t#0,r0')
        for f in names:
            if f in fl: self.st_g(f)
    # ---- the conditions: T from the struct's flags (when no compare can be used)
    def flag_bit(self, f, reg):          # reg = 1 if flag f is set
        a = self.a
        if f == 'C': self.ld_g('C', 'r0'); a.I('cmp/pl\tr0', 'movt\t%s' % reg)
        elif f == 'Z': self.ld_g('Z', 'r0'); a.I('tst\tr0,r0', 'movt\t%s' % reg)
        elif f == 'S': self.ld_g('S', 'r0'); a.I('shll\tr0', 'movt\t%s' % reg)
        elif f == 'O': self.ld_g('O', 'r0'); a.I('tst\tr0,r0', 'movt\t%s' % reg, 'mov\t#1,r0', 'xor\tr0,%s' % reg)
        elif f == 'P':
            self.ld_g('P', 'r0'); a.I('extu.b\tr0,r0'); a.lit('r1', '_v33_parity'); a.I('mov.b\t@(r0,r1),%s' % reg)
    def cond_T(self, c):
        """T = 1 when condition c (Jcc's low nibble) does NOT hold, from the struct: returns 'bf' (branch when it holds)"""
        a = self.a
        base = c >> 1; inv = c & 1
        # (docs/37: a condition of one flag - T straight from the flag's word, no 0 / 1 made of it and tested again:
        # two instructions less at every jump that is not joined to its compare. T = 1 here when the condition holds)
        if not os.environ.get('SHGEN_PLAIN'):
            if base == 0: self.ld_g('O', 'r0'); a.I('tst\tr0,r0'); return 'bt' if inv else 'bf'     # (T = O clear)
            if base == 1: self.ld_g('C', 'r0'); a.I('cmp/pl\tr0'); return 'bf' if inv else 'bt'
            if base == 2: self.ld_g('Z', 'r0'); a.I('tst\tr0,r0'); return 'bf' if inv else 'bt'
            if base == 4: self.ld_g('S', 'r0'); a.I('shll\tr0'); return 'bf' if inv else 'bt'
        if base == 0: self.flag_bit('O', 'r2')
        elif base == 1: self.flag_bit('C', 'r2')
        elif base == 2: self.flag_bit('Z', 'r2')
        elif base == 3: self.flag_bit('C', 'r2'); self.flag_bit('Z', 'r3'); a.I('or\tr3,r2')
        elif base == 4: self.flag_bit('S', 'r2')
        elif base == 5: self.flag_bit('P', 'r2')
        elif base == 6: self.flag_bit('S', 'r2'); self.flag_bit('O', 'r3'); a.I('xor\tr3,r2')
        else: self.flag_bit('S', 'r2'); self.flag_bit('O', 'r3'); a.I('xor\tr3,r2'); self.flag_bit('Z', 'r3'); a.I('or\tr3,r2')
        a.I('tst\tr2,r2')        # T = !cond
        return 'bt' if inv else 'bf'

    # ------------------------------------------------------------------------- one instruction (not the last of a block)
    def insn(self, k, ir, d, fl, fuse):
        """fl: the flags live after it that it writes (to go into the struct); fuse: the Jcc that follows reads its
        flags from a compare here - returns the branch to take ('bt'/'bf') then, else None"""
        a = self.a; kind = ir[0]; self.ea_par = None
        self.vsite = (((k[0] << 4) + k[1]) & 0xfffff) in self.vsites
        self.psite = (((k[0] << 4) + k[1]) & 0xfffff) in self.psites
        if kind == 'nop': return None
        if kind == 'mov':
            w, dst, src = ir[1], ir[2], ir[3]
            if isinstance(dst, Reg) and dst.w and isinstance(src, Imm): self.imm(VR[dst.i], src.v); self.dirty.discard(VR[dst.i]); return None
            if isinstance(dst, Reg) and dst.w and isinstance(src, Mem):
                # (docs/32, the audit: SP loaded from memory is cleaned at once - push() takes SP as clean but for an
                # add's carry, and a word loaded lazily is sign-extended. The game's six such loads are each followed
                # by the block's end, which cleaned it: the same code either way.)
                b = self.ea(src); self.rd_mem(b, 1, VR[dst.i], lazy=dst.i != SP); return None
            if isinstance(src, Reg) and src.w:
                if isinstance(dst, Reg) and dst.w:
                    a.I('mov\t%s,%s' % (VR[src.i], VR[dst.i]))
                    if VR[src.i] in self.dirty: self.dirty.add(VR[dst.i])
                    else: self.dirty.discard(VR[dst.i])
                    return None
                if isinstance(dst, Mem): self.put(dst, VR[src.i]); return None
            if isinstance(dst, Reg) and not dst.w and isinstance(src, Imm):
                r = VR[dst.i >> 1]; c = src.v & 0xff
                if dst.i & 1:
                    a.I('extu.b\t%s,%s' % (r, r)); self.dirty.discard(r)
                    if c:
                        a.I('mov\t#%d,r3' % (c if c < 128 else c - 256), 'shll8\tr3')
                        if c >= 128: a.I('extu.w\tr3,r3')
                        a.I('or\tr3,%s' % r)
                else:
                    a.I('shlr8\t%s' % r, 'shll8\t%s' % r)
                    if c: self.imm('r3', c, 0); a.I('or\tr3,%s' % r)
                return None
            v, _ = self.get(src, 'r2', keep=False)
            if isinstance(v, str) and v in ('r0', 'r1'): a.I('mov\t%s,r2' % v); v = 'r2'
            self.put(dst, v, clob=True); return None
        if kind == 'alu': return self.alu(ir, fl, fuse)
        if kind == 'incdec':
            _, op, w, o = ir
            v, b = self.get(o, 'r2')
            if v != 'r2': a.I('mov\t%s,r2' % v)
            a.I('mov\tr2,r3', 'add\t#%d,r2' % (1 if op == 'inc' else -1), 'extu.w\tr2,r2' if w else 'extu.b\tr2,r2')
            self.put(o, 'r2', b)
            if 'O' in fl:
                self.imm('r1', (0x7fff if w else 0x7f) if op == 'inc' else (0x8000 if w else 0x80), 1)
                a.I('cmp/eq\tr1,r3', 'movt\tr0'); self.st_g('O')
            if 'A' in fl: a.I('mov\tr2,r0', 'xor\tr3,r0', 'xor\t#1,r0', 'and\t#16,r0'); self.st_g('A')
            self.flags_szp(fl, 'r2', w)
            if fuse is not None: return self.fuse_res(fuse, 'r2', w)
            return None
        if kind == 'push':
            if isinstance(ir[1], Reg) and ir[1].w and ir[1].i != SP: self.push(VR[ir[1].i]); return None
            v, _ = self.get(ir[1], 'r2')
            self.push(v); return None
        if kind == 'pop':
            self.pop('r2'); self.put(ir[1], 'r2'); return None
        if kind == 'pushseg':
            self.ld_g(O['s'] + 4 * ir[1], 'r2'); self.push('r2'); return None
        if kind == 'popseg':
            self.pop('r2'); self.set_seg(ir[1], 'r2'); return None
        if kind == 'movfromseg':
            self.ld_g(O['s'] + 4 * ir[2], 'r2'); self.put(ir[1], 'r2'); return None
        if kind == 'movtoseg':
            v, _ = self.get(ir[2], 'r2')
            if v != 'r2': a.I('mov\t%s,r2' % v)
            self.set_seg(ir[1], 'r2')
            return None
        if kind == 'lea':
            m = ir[2]; r = VR[ir[1].i]
            if not m.regs: self.imm(r, m.disp); return None
            a.I('mov\t%s,r2' % VR[m.regs[0]])
            if len(m.regs) > 1: a.I('add\t%s,r2' % VR[m.regs[1]])
            if m.disp:
                if -128 <= s16(m.disp) <= 127: a.I('add\t#%d,r2' % s16(m.disp))
                else: a.lit('r3', m.disp); a.I('add\tr3,r2')
            a.I('extu.w\tr2,%s' % r); self.dirty.discard(r); return None
        if kind == 'lptr':
            seg, reg, m = ir[1], ir[2], ir[3]
            b = self.ea(m); self.rd_mem(b, 1, 'r2')
            # the segment word at ea + 2 within the same 64 KB (an offset of 0xFFFE wraps)
            a.I('mov\tr0,r3', 'add\t#2,r0'); self.rd_mem(b, 1, 'r4')
            a.I('mov\tr3,r0')
            a.I('mov\tr2,%s' % VR[reg.i]); self.dirty.discard(VR[reg.i])
            self.set_seg(seg, 'r4'); return None
        if kind == 'xchg':
            w, x, y = ir[1], ir[2], ir[3]
            # (docs/32, the audit: a byte exchanged between memory and a high byte register - put() of that register
            # uses r0, which holds the memory operand's address: left to C. The game has none.)
            if isinstance(x, Mem) and not w and (y.i & 1): raise Unsupported('xchg mem,high byte')
            vx, bx = self.get(x, 'r2')
            if vx != 'r2': a.I('mov\t%s,r2' % vx)
            vy, _ = self.get(y, 'r3')
            if vy != 'r3': a.I('mov\t%s,r3' % vy)
            if isinstance(x, Mem): self.put(y, 'r2'); self.put(x, 'r3', bx)
            else: self.put(x, 'r3'); self.put(y, 'r2')
            return None
        if kind == 'cbw':
            a.I('extu.b\tr8,r8', 'exts.b\tr8,r2', 'shlr8\tr2', 'shll8\tr2', 'extu.w\tr2,r2', 'or\tr2,r8'); self.dirty.discard('r8'); return None
        if kind == 'cwd':
            a.I('exts.w\tr8,r10', 'shlr16\tr10'); self.dirty.discard('r10'); return None
        if kind == 'shift': return self.shift(ir, fl, fuse)
        if kind == 'not':
            v, b = self.get(ir[2], 'r2')
            a.I('not\t%s,r2' % v, 'extu.w\tr2,r2' if ir[1] else 'extu.b\tr2,r2'); self.put(ir[2], 'r2', b); return None
        if kind == 'neg':
            w = ir[1]; v, b = self.get(ir[2], 'r2')
            if v != 'r2': a.I('mov\t%s,r2' % v)
            if 'C' in fl: a.I('tst\tr2,r2', 'movt\tr4')            # (r4 = the value was 0: C = !r4)
            a.I('neg\tr2,r2', 'extu.w\tr2,r2' if w else 'extu.b\tr2,r2'); self.put(ir[2], 'r2', b)
            if 'C' in fl: a.I('mov\tr4,r0', 'xor\t#1,r0'); self.st_g('C')
            self.flags_szp(fl, 'r2', w)
            return self.fuse_res(fuse, 'r2', w) if fuse is not None else None
        if kind == 'mulu':
            v, b = self.get(ir[1], 'r2')
            a.I('mulu.w\t%s,r8' % v, 'sts\tmacl,r2', 'extu.w\tr2,r8', 'mov\tr2,r10', 'shlr16\tr10'); self.dirty -= {'r8', 'r10'}
            if fl & {'C', 'O'}:
                a.I('tst\tr10,r10', 'movt\tr0', 'xor\t#1,r0')
                if 'C' in fl: self.st_g('C')
                if 'O' in fl: self.st_g('O')
            return None
        if kind == 'cmc':
            self.flag_bit('C', 'r2'); a.I('mov\t#1,r0', 'xor\tr2,r0'); self.st_g('C'); return None
        if kind in ('clc', 'stc'):
            a.I('mov\t#%d,r0' % (kind == 'stc')); self.st_g('C'); return None
        if kind == 'setif':
            a.I('mov\t#%d,r0' % ir[1]); self.st_g('IF', 'b'); return None
        if kind == 'setdf':
            a.I('mov\t#%d,r0' % ir[1]); self.st_g('DF', 'b'); return None
        if kind == 'leave':
            a.I('mov\tr13,r12'); self.pop('r13'); return None
        if kind == 'cbw': return None
        if kind == 'io':
            self.clean_all()
            op, port = ir[1], ir[2]
            if port is None: a.I('mov\tr10,r4')
            else: self.imm('r4', port)
            if op in (0xe6, 0xe7, 0xee, 0xef): a.I('mov\tr8,r5' if op & 1 else 'extu.b\tr8,r5')
            self.light_out(); a.jsr({0xe4: '_io_rb', 0xe5: '_io_rw', 0xe6: '_io_wb', 0xe7: '_io_ww',
                                     0xec: '_io_rb', 0xed: '_io_rw', 0xee: '_io_wb', 0xef: '_io_ww'}[op])
            if op in (0xe4, 0xec): a.I('extu.b\tr0,r2'); self.light_in(); a.I('shlr8\tr8', 'shll8\tr8', 'or\tr2,r8')
            elif op in (0xe5, 0xed): a.I('extu.w\tr0,r8'); self.light_in()
            else: self.light_in()
            return None
        if kind == 'str': return self.string(ir, d)
        if kind == 'strcmp': return self.strcmp(ir, d, fl)
        if kind == 'pushf':
            a.lit('r1', '_gen_psw'); a.I('jsr\t@r1', 'nop', 'mov\tr0,r2'); self.push('r2'); return None
        if kind == 'popf':
            self.pop('r4'); a.lit('r1', '_gen_setpsw'); a.I('jsr\t@r1', 'nop'); return None
        raise Unsupported(kind)
    def strcmp(self, ir, d, fl):
        """CMPS / SCAS, REPE / REPNE: MAME's SUBW / SUBB of each pair, the flags from the last (none if CW is 0)"""
        a = self.a; op, rep = ir[1], ir[2]; w = op & 1
        seg0 = d.prefix if d.prefix is not None else 3
        self.clean_all()
        a.I('mov.b\t@(%d,gbr),r0' % O['DF'], 'extu.b\tr0,r0', 'shll\tr0', 'mov\t#1,r4', 'sub\tr0,r4')
        if w: a.I('shll\tr4')
        top = a.new('s'); end = a.new('e'); out = a.new('z')
        if rep: a.I('tst\tr9,r9'); a.br('bt', out)
        a.lab(top)
        # src: ES (DS1):IY; dst: AW / AL (SCAS) or DS0:IX (CMPS)
        a.I('mov.l\t@(%d,gbr),r0' % O['sb'], 'add\tr7,r0'); self.rd_mem(MEMSS, w, 'r3')
        if op in (0xa6, 0xa7):
            b = self.str_src(seg0); self.rd_mem(b, w, 'r2')
            a.I('add\tr4,r14', 'extu.w\tr14,r14')
        else:
            a.I('mov\tr8,r2' if w else 'extu.b\tr8,r2')
            if w: a.I('extu.w\tr2,r2')
        a.I('add\tr4,r7', 'extu.w\tr7,r7')
        if rep:
            a.I('add\t#-1,r9', 'extu.w\tr9,r9', 'cmp/eq\tr3,r2')        # T = ZF
            a.br('bt' if rep == 'repne' else 'bf', end)
            a.I('tst\tr9,r9'); a.br('bf', top)
        a.lab(end)
        if fl:
            a.I('mov\tr2,r1', 'sub\tr3,r1', 'mov\tr1,r4')     # r4: the untruncated result (r1 free for the flags)
            self.flags_arith(fl, 'sub', w, 'r2', 'r3', 'r4')
        a.lab(out)
        return None

    def push(self, v):
        a = self.a
        self.dirty.discard('r12')        # (SP: add and extu below)
        if v in ('r0', 'r1'): a.I('mov\t%s,r2' % v); v = 'r2'
        # (SP is always even: no push or pop at an odd SP in the 12 windows, docs/12 - the word written as one)
        # (SP is never near 0 or 0xFFFF - the stack is at ~0xEFxx: no wrap to clean, docs/13)
        a.I('add\t#-2,r12', 'mov\tr12,r0', 'mov.w\t%s,@(r0,%s)' % (v, MEMSS))
    def pop(self, dst):
        a = self.a
        self.clean('r12')
        a.I('mov\tr12,r0', 'mov.w\t@(r0,%s),%s' % (MEMSS, dst), 'add\t#2,r12', 'extu.w\t%s,%s' % (dst, dst))
        self.dirty.discard(dst)
    def set_seg(self, i, v):
        a = self.a
        if i == 2: raise Unsupported('SS written')
        a.I('mov\t%s,r0' % v); self.st_g(O['s'] + 4 * i)
        # sb = (s << 4) + (v33_mem - _gen_ssb), or 0 for page E (its own array with V33_EPAGE: shgen_rt.s _gen_sbase)
        a.I('shll2\tr0', 'shll2\tr0'); a.lit('r1', 0xe0000); a.I('cmp/eq\tr1,r0'); a.lit('r1', '_gen_sbk')
        nz = a.new('k'); a.I('bf/s\t%s' % nz, 'add\tr1,r0', 'mov\t#0,r0'); a.lab(nz)
        self.st_g(O['sb'] + 4 * i)
        if i == 3: a.I('mov\t%s,%s' % (MEMSS, MEM), 'add\tr0,%s' % MEM)       # (r6: DS0's base)

    def alu(self, ir, fl, fuse):
        a = self.a
        _, op, w, dst, src = ir
        mask = 'extu.w' if w else 'extu.b'
        if isinstance(src, Mem) and isinstance(dst, Mem): raise Unsupported('mem mem')
        cin = op in ('adc', 'sbb')
        if op in ('cmp', 'test') and w and isinstance(dst, Mem) and isinstance(src, Imm) and not fl and fuse is not None:
            # a memory word against a constant: both sign-extended (the order of 16-bit values, signed or not, is
            # kept by sign-extension), so the word needs no extension; a test: the constant zero-extended
            b = self.ea(dst); self.rd_mem(b, 1, 'r2', sx=True)
            v = src.v & 0xffff
            if op == 'test':
                self.imm('r3', v); return self.fuse_test(fuse, 'r2', 'r3', 1)
            if -128 <= s16(v) <= 127: a.I('mov\t#%d,r3' % s16(v))
            else: a.lit('r3', s16(v) & 0xffffffff)
            return self.fuse_cmp(fuse, 'r2', 'r3', 1, sx=True)
        if not w and isinstance(dst, Reg) and op in ('and', 'or', 'xor', 'test') and (isinstance(src, Imm) or (isinstance(src, Reg) and op != 'and' and op != 'test')):
            # a byte register: the operation on its own byte (the high one swapped down and back), no extraction
            R = VR[dst.i >> 1]; hi = dst.i & 1
            if isinstance(src, Imm):
                c = src.v & 0xff
                if op == 'test':
                    a.I('%s\t%s,r0' % ('swap.b' if hi else 'mov', R), 'tst\t#%d,r0' % c)
                    if not fl and fuse is not None and (fuse[0] >> 1) in (2, 3): return 'bf' if fuse[0] & 1 else 'bt'
                    a.I('and\t#%d,r0' % c, 'extu.b\tr0,r4')
                    self.flags_zero(fl, 'COA'); self.flags_szp(fl, 'r4', 0)
                    return self.fuse_res(fuse, 'r4', 0, logic=True) if fuse is not None else None
                if op == 'and':
                    if c == 0xff: s3 = None
                    elif c >= 0x80: a.I('mov\t#%d,r3' % (c - 256)); s3 = 'r3'
                    else: a.lit('r3', 0xffffff00 | c); s3 = 'r3'
                elif c == 0: s3 = None
                else: self.imm('r3', c, 0); s3 = 'r3'
            else:
                s3, _ = self.get(src, 'r3')
            if hi: a.I('swap.b\t%s,%s' % (R, R))
            if s3: a.I('%s\t%s,%s' % (op, s3, R))
            if fl or fuse is not None: a.I('extu.b\t%s,r4' % R)
            if hi: a.I('swap.b\t%s,%s' % (R, R))
            self.flags_zero(fl, 'COA'); self.flags_szp(fl, 'r4', 0)
            return self.fuse_res(fuse, 'r4', 0, logic=True) if fuse is not None else None
        if cin: self.flag_bit('C', 'r4')            # (MAME: src += CF; the carry first: it needs r0)
        # the source: r3 (or a word register itself); a memory source leaves r0 free again
        self._src_at = len(a.items)
        if isinstance(src, Mem):
            b = self.ea(src); self.rd_mem(b, w, 'r3', keep=False); s = 'r3'
        else:
            s, _ = self.get(src, 'r3')
        if cin:
            if s != 'r3': a.I('mov\t%s,r3' % s); s = 'r3'
            a.I('add\tr4,r3')
        # the destination's value: r2 (or a word register); a memory one keeps its address in r0
        dv, db = self.get(dst, 'r2', keep=op not in ('cmp', 'test'))
        if op in ('cmp', 'test'):
            if op == 'test':
                if fl:
                    a.I('mov\t%s,r4' % dv, 'and\t%s,r4' % s)
                    self.flags_zero(fl, 'COA'); self.flags_szp(fl, 'r4', w)
                    return self.fuse_res(fuse, 'r4', w, logic=True) if fuse is not None else None
                return self.fuse_test(fuse, dv, s, w) if fuse is not None else None
            if fl:
                a.I('mov\t%s,r4' % dv, 'sub\t%s,r4' % s); self.flags_arith(fl, 'sub', w, dv, s, 'r4')
            return self.fuse_cmp(fuse, dv, s, w) if fuse is not None else None
        fk = {'add': 'add', 'adc': 'add', 'sub': 'sub', 'sbb': 'sub'}.get(op, 'logic')
        # a word register's operation in place, when no flag needs the operands (C, O, A)
        if isinstance(dst, Reg) and dst.w and not (fk != 'logic' and fl & {'C', 'O', 'A'}) and not (fuse is not None and fk != 'logic' and (fuse[0] >> 1) not in (2, 4)):
            D = VR[dst.i]
            a.items = a.items[:self._mark] if hasattr(self, '_mark') and False else a.items
            if fk != 'logic' and isinstance(src, Imm) and -128 <= s16(src.v if op in ('add', 'adc') else (-src.v) & 0xffff) <= 127 and not cin:
                k8 = s16(src.v) if op == 'add' else s16((-src.v) & 0xffff)
                self._undo_src(s)
                a.I('add\t#%d,%s' % (k8, D))
            elif op == 'and' and isinstance(src, Imm) and src.v == 0xff:
                self._undo_src(s); a.I('extu.b\t%s,%s' % (D, D))
            else:
                a.I('%s\t%s,%s' % ({'add': 'add', 'adc': 'add', 'sub': 'sub', 'sbb': 'sub', 'and': 'and', 'or': 'or', 'xor': 'xor'}[op], s, D))
            if fk != 'logic': self.dirty.add(D)          # (add / sub: the carry left in the upper half until needed)
            elif op == 'and': self.dirty.discard(D)
            if fk == 'logic': self.flags_zero(fl, 'COA')
            self.flags_szp(fl, D, 1)
            if fuse is not None: self.clean(D); return self.fuse_res(fuse, D, 1, logic=(fk == 'logic'))
            return None
        a.I('mov\t%s,r4' % dv, '%s\t%s,r4' % ({'add': 'add', 'adc': 'add', 'sub': 'sub', 'sbb': 'sub', 'and': 'and', 'or': 'or', 'xor': 'xor'}[op], s))
        if fk != 'logic' and fl & {'C', 'O', 'A'}:
            # (these flags need the operands and the untruncated result: the truncated one goes through r1)
            if isinstance(dst, Reg) and dst.w:
                if s == VR[dst.i]: a.I('mov\t%s,r3' % s); s = 'r3'
                if dv != 'r2': a.I('mov\t%s,r2' % dv); dv = 'r2'
            a.I('%s\tr4,r1' % mask)
            self.put(dst, 'r1', db)
            self.flags_arith(fl, fk, w, dv, s, 'r4')
            a.I('%s\tr4,r4' % mask)
        else:
            if fk != 'logic': a.I('%s\tr4,r4' % mask)
            self.put(dst, 'r4', db)
            if fk == 'logic': self.flags_zero(fl, 'COA')
            self.flags_szp(fl, 'r4', w)
        if fuse is not None: return self.fuse_res(fuse, 'r4', w, logic=(fk == 'logic'))
        return None
    def _undo_src(self, s):
        # (an immediate the instruction takes itself: its load into r3 dropped - only right after it)
        a = self.a
        if isinstance(s, str) and s == 'r3' and len(a.items) - self._src_at in (1,) and a.items[-1][0] in ('i', 'lit'):
            a.items.pop()
    def keep(self, r):
        # (a value to write to memory may not be r1: the odd-address path uses r1)
        self.a.I('mov\t%s,r3' % r); return 'r3'

    # ---- fused conditions: T and the branch, from registers (fuse = (cond nibble, flags read))
    def fuse_cmp(self, fuse, d, s, w, sx=False):
        a = self.a; c = fuse[0]; base, inv = c >> 1, c & 1
        if sx and base in (6, 7):      # (sign-extended already)
            a.I('cmp/gt\t%s,%s' % (d, s) if base == 6 else 'cmp/ge\t%s,%s' % (d, s))
            return 'bf' if inv else 'bt'
        if base == 1: a.I('cmp/hi\t%s,%s' % (d, s)); t = True          # C: s > d
        elif base == 2: a.I('cmp/eq\t%s,%s' % (s, d)); t = True        # Z
        elif base == 3: a.I('cmp/hs\t%s,%s' % (d, s)); t = True        # C|Z: s >= d
        elif base in (6, 7):
            a.I('%s\t%s,r1' % ('exts.w' if w else 'exts.b', d), '%s\t%s,r4' % ('exts.w' if w else 'exts.b', s))
            a.I('cmp/gt\tr1,r4' if base == 6 else 'cmp/ge\tr1,r4'); t = True    # L: s > d ; LE: s >= d
        elif base == 4:
            a.I('mov\t%s,r1' % d, 'sub\t%s,r1' % s, '%s\tr1,r1' % ('exts.w' if w else 'exts.b'), 'cmp/pz\tr1'); t = False  # T = !S
        else: return None
        hold = t != bool(inv)        # the branch is taken when T == hold
        return 'bt' if hold else 'bf'
    def fuse_test(self, fuse, d, s, w):
        a = self.a; c = fuse[0]; base, inv = c >> 1, c & 1
        if base in (2, 3):      # Z (C is 0: C|Z = Z)
            a.I('tst\t%s,%s' % (s, d)); return 'bf' if inv else 'bt'
        a.I('mov\t%s,r4' % d, 'and\t%s,r4' % s); return self.fuse_res(fuse, 'r4', w, logic=True)
    def fuse_res(self, fuse, r, w, logic=False):
        """Z and S from a result r (truncated); C, O: 0 after a logic operation"""
        a = self.a; c = fuse[0]; base, inv = c >> 1, c & 1
        if base == 2: a.I('tst\t%s,%s' % (r, r)); return 'bf' if inv else 'bt'
        if base == 4: a.I('%s\t%s,r1' % ('exts.w' if w else 'exts.b', r), 'cmp/pz\tr1'); return 'bt' if inv else 'bf'
        if logic:
            if base == 3: a.I('tst\t%s,%s' % (r, r)); return 'bf' if inv else 'bt'                 # C|Z = Z
            if base == 6: a.I('%s\t%s,r1' % ('exts.w' if w else 'exts.b', r), 'cmp/pz\tr1'); return 'bt' if inv else 'bf'   # S != O = S
            if base == 1: a.I('sett'); return 'bf' if not inv else 'bt'                 # C = 0: never / always
        return None
    def can_fuse(self, ir, c):
        """can this instruction's compare stand for Jcc c's condition? (else the flags go to the struct)"""
        base = c >> 1; kind = ir[0]
        if kind == 'alu':
            op = ir[1]
            if op == 'cmp': return base in (1, 2, 3, 4, 6, 7)
            if op == 'test': return base in (2, 3, 4)
            if op in ('and', 'or', 'xor'): return base in (1, 2, 3, 4, 6)
            if op in ('add', 'sub', 'adc', 'sbb'): return base in (2, 4)
        if kind in ('incdec', 'neg'): return base in (2, 4)
        return False

    # ---- shifts (MAME's macros). C goes to r1, O to r4 first: a memory operand's address stays in r0 until written
    def shift(self, ir, fl, fuse):
        a = self.a
        _, op, w, o, c = ir
        if c > 31: raise Unsupported('shift > 31')
        v, b = self.get(o, 'r2')
        if v != 'r2': a.I('mov\t%s,r2' % v)
        msk = 'extu.w' if w else 'extu.b'
        a.I('mov\tr2,r3')            # r3: the source
        def ovf():                   # r4 = (src ^ dst) & top bit
            a.I('mov\tr2,r4', 'xor\tr3,r4', 'shll16\tr4')
            if not w: a.I('shll8\tr4')
            a.I('shll\tr4', 'movt\tr4')
        cf = of = False
        if op == 'shl':
            n = c
            while n >= 16: a.I('shll16\tr2'); n -= 16
            while n >= 8: a.I('shll8\tr2'); n -= 8
            while n >= 2: a.I('shll2\tr2'); n -= 2
            if n: a.I('shll\tr2')
            if 'C' in fl:            # (MAME: the bit 16 / 8 of the shifted value)
                a.I('mov\tr2,r1', 'shlr16\tr1' if w else 'shlr8\tr1', 'shlr\tr1', 'movt\tr1'); cf = True
            if 'O' in fl and c == 1: ovf(); of = True
            a.I('%s\tr2,r2' % msk)
        elif op == 'shr':
            n = c - 1
            while n >= 16: a.I('shlr16\tr2'); n -= 16
            while n >= 8: a.I('shlr8\tr2'); n -= 8
            while n >= 2: a.I('shlr2\tr2'); n -= 2
            if n: a.I('shlr\tr2')
            a.I('shlr\tr2')                     # T: the last bit out
            if 'C' in fl: a.I('movt\tr1'); cf = True
            if 'O' in fl and c == 1: ovf(); of = True
        elif op == 'sar':
            a.I('%s\tr2,r2' % ('exts.w' if w else 'exts.b'))
            for _ in range(c): a.I('shar\tr2')
            if 'C' in fl: a.I('movt\tr1'); cf = True
            a.I('%s\tr2,r2' % msk)
            if 'O' in fl and c == 1: a.I('mov\t#0,r4'); of = True
        elif op == 'rol':            # by 1: the top bit to bit 0 and to C
            a.I('mov\tr3,r1', 'shll16\tr1')
            if not w: a.I('shll8\tr1')
            a.I('shll\tr1', 'movt\tr1', 'shll\tr2', 'or\tr1,r2')
            cf = 'C' in fl
            if 'O' in fl: ovf(); of = True
            a.I('%s\tr2,r2' % msk)
        elif op == 'ror':            # by 1: bit 0 to the top and to C
            a.I('shlr\tr2', 'movt\tr1', 'mov\tr1,r4')
            a.I('shll16\tr4' if w else 'shll8\tr4', 'shlr\tr4', 'or\tr4,r2')
            cf = 'C' in fl
            if 'O' in fl: ovf(); of = True
        else: raise Unsupported(op)
        self.put(o, 'r2', b)
        if cf: a.I('mov\tr1,r0'); self.st_g('C')
        if of: a.I('mov\tr4,r0'); self.st_g('O')
        if op in ('shl', 'shr', 'sar'): self.flags_szp(fl, 'r2', w)
        if fuse is not None and op in ('shl', 'shr', 'sar'): return self.fuse_res(fuse, 'r2', w)
        return None

    def str_src(self, seg):
        # (a string's source DS0:IX, or another segment by its prefix: r0 and the base)
        a = self.a
        if seg in (2, 3): a.I('mov\tr14,r0'); return MEMSS if seg == 2 else MEM
        a.I('mov.l\t@(%d,gbr),r0' % (O['sb'] + 4 * seg), 'add\tr14,r0'); return MEMSS
    # ---- string instructions (MOVS / STOS / LODS, REP MOVS / STOS)
    def string(self, ir, d):
        a = self.a; op, rep = ir[1], ir[2]; w = op & 1
        seg0 = d.prefix if d.prefix is not None else 3
        # DF: the step's sign (MAME: -2 * DF + 1 / -4 * DF + 2)
        a.I('mov.b\t@(%d,gbr),r0' % O['DF'], 'extu.b\tr0,r0', 'shll\tr0', 'mov\t#1,r4', 'sub\tr0,r4')   # r4 = 1 - 2 DF
        if w: a.I('shll\tr4')
        top = a.new('s'); end = a.new('e')
        self.clean_all()
        if rep:
            a.lab(top); a.I('tst\tr9,r9'); a.br('bt', end)
        if op in (0xa4, 0xa5):
            b = self.str_src(seg0)
            self.rd_mem(b, w, 'r2')
            a.I('mov.l\t@(%d,gbr),r0' % (O['sb'] + 0), 'add\tr7,r0'); self.wr_mem(MEMSS, w, 'r2')
            a.I('add\tr4,r7', 'extu.w\tr7,r7', 'add\tr4,r14', 'extu.w\tr14,r14')
        elif op in (0xaa, 0xab):
            if w: v = 'r8'
            else: a.I('extu.b\tr8,r2'); v = 'r2'
            a.I('mov.l\t@(%d,gbr),r0' % (O['sb'] + 0), 'add\tr7,r0'); self.wr_mem(MEMSS, w, v)
            a.I('add\tr4,r7', 'extu.w\tr7,r7')
        else:
            b = self.str_src(seg0)
            if w: self.rd_mem(b, 1, 'r8')
            else: self.rd_mem(b, 0, 'r2'); a.I('shlr8\tr8', 'shll8\tr8', 'or\tr2,r8')
            a.I('add\tr4,r14', 'extu.w\tr14,r14')
        if rep:
            a.I('add\t#-1,r9'); a.bra(top); a.lab(end)
        return None

    # ---------------------------------------------------------------------------------------- a whole function
    def function(self, f, name, region, info):
        an = self.an; dec, blocks, live_in, irqpt = an['dec'], an['blocks'], an['live_in'], an['irqpt']
        fi = an['fi']; fentry, ind_t, alt_ret = fi['fentry'], fi['ind_t'], fi['alt_ret']
        inreg = set(region)
        Asm.sfx = '_' + name
        a = self.a = Asm(); self.cold = []; self.dirty = set(); self.cold_at = None
        lab = lambda k: info['lab'](k) + '_' + name; nm_f = info['nm_f']
        calls = any(dec[blocks[b][0][-1]][0].kind in ('call', 'ind') for b in region)
        # every instruction decoded first (a function with one this cannot do stays C, unless it is a plain one)
        irs = {}
        for b in region:
            for k in blocks[b][0]:
                d, body = dec[k]
                if body is None: irs[k] = ('fallback',); continue
                ir, di = decode(self.rom, k[0], k[1])
                if ir is None:
                    if d.kind != 'seq' or 'm_ip' in body.replace('m_ip = 0x', ''): raise Unsupported(di)
                    irs[k] = ('stub',)
                else: irs[k] = (ir, di)
        a.cat('entry')
        # the entries: A_<name> (V33 registers in SH-2 registers), RS_<name> (resume: IP in the struct)
        ep = []
        a.lab('A_%s' % name)
        a.I('sts.l\tpr,@-r15')          # (always: the exits return through the epilogue; the entry block follows)
        self.uses_irq = self.uses_nest = False
        exits = []      # the shared tails
        order = [f] + sorted(x for x in region if x != f)
        for bi, b in enumerate(order):
            self.next_block = order[bi + 1] if bi + 1 < len(order) else None
            self.fell = False
            seq, succ, known = blocks[b]
            last = dec[seq[-1]][0]; lk = seq[-1]
            # the flags live after each instruction (backwards from the block's end)
            out = set(self.an['live_out'][b])        # (xlat.py's rule: --exit-dead, returns, indirect jumps)
            la = {}; live = set(out)
            for k in reversed(seq):
                la[k] = set(live)
                rd, wr = self.use[k]
                live = (live - (wr - rd)) | (rd & set(FLAGS))
            a.lab(lab(b))
            self.dirty = set()
            a.cat('block')
            if b in an['idle']:
                self.imm('r0', b[1]); self.st_g('ip', 'w')      # (which wait loop: v33_idle() reads IP)
                self.ccall('_v33_idle')
                if not self.count:      # (the game build: the wait may end the run - v33_unwind, IP the wait's)
                    st = a.new('t'); self.unw_ld(); a.I('tst\tr0,r0'); a.br('bf', st)
                    t = self.coldasm(); t.lab(st); self.imm('r0', b[1]); self.st_g('ip', 'w'); self.exit_all(); self.coldend()
            if b in irqpt: a.cat('irq'); self.irq_point(b)
            if self.count: a.cat('count'); self.count_block(b, len(seq))
            # the instructions
            fuse_br = None
            for j, k in enumerate(seq):
                ent = irs[k]
                if ent[0] == 'fallback':
                    self.imm('r2', k[1]); a.I('mov\tr2,r0'); self.st_g('ip', 'w')
                    lin = ((k[0] << 4) + k[1]) & 0xfffff
                    self.sync_out(); a.lit('r4', lin); a.jsr('_v33_fallback'); self.sync_in()
                    continue
                if ent[0] == 'stub':
                    a.cat('stub'); self.stub(k); continue
                ir, di = ent
                if k == lk and ir[0] in ('jcc', 'loop', 'jmp', 'call', 'callind', 'callfarind', 'jmpind', 'ret', 'retf', 'iret', 'callfar', 'jmpfar'): break
                rd, wr = self.use[k]
                fl = (wr & set(FLAGS)) & la[k]
                # a compare or test before the block's Jcc: one SH-2 compare and branch, if the Jcc reads only its
                # flags; what is live past the Jcc still goes to the struct
                fuse = None
                if j == len(seq) - 2 and irs[lk][0] not in ('fallback', 'stub') and irs[lk][0][0] == 'jcc':
                    c = irs[lk][0][1]; rj, _ = self.use[lk]
                    if (rj & set(FLAGS)) <= (wr & set(FLAGS)) and self.can_fuse(ir, c): fuse = (c,)
                self.island()
                a.cat(ir[0] if ir[0] != 'alu' else 'alu_' + ir[1]); n_items, n_cold, n_n = len(a.items), len(self.cold), a.n
                try:
                    r = self.insn(k, ir, di, (fl & la[lk]) if fuse else fl, fuse)
                    if fuse is not None and r is None: raise Unsupported('fuse')
                    fuse_br = r if fuse is not None else None
                except Unsupported as u:
                    del a.items[n_items:]; del self.cold[n_cold:]
                    if str(u) == 'fuse':
                        self.insn(k, ir, di, fl, None); fuse_br = None
                    else:
                        self.stub(k); fuse_br = None
                if self.cold and self.cold_at is None: self.cold_at = n_items
                if ir[0] in ('movtoseg', 'popseg') and k == lk:     # (MOV / POP to a segment: no interrupt before the next)
                    a.I('mov\t#1,r0', 'mov.b\tr0,@(%d,gbr)' % O['NI'])
            # the block's end (every register clean: the next block, a call, a return expect them so)
            self.clean_all()
            ent = irs[lk]
            if ent[0] in ('fallback', 'stub') or ent[0][0] not in ('jcc', 'loop', 'jmp', 'call', 'callind', 'callfarind', 'jmpind', 'ret', 'retf', 'iret', 'callfar', 'jmpfar'):
                fall = (lk[0], last.ip)
                if ent[0] == 'fallback': self.exit_to(None)
                elif last.kind == 'seq': self.go(fall, inreg, fentry, nm_f, lab)
                else: raise Unsupported('end %s' % last.kind)
                if not self.fell: a.pool(); self.flush_cold()
                continue
            ir, di = ent
            fall = (lk[0], last.ip)
            kind = ir[0]
            a.cat('end_' + kind)
            if kind == 'jcc':
                t = (lk[0], ir[2])
                if fuse_br is None: brc = self.cond_T(ir[1])
                else: brc = fuse_br
                self.cond_go(brc, t, fall, inreg, fentry, nm_f, lab)
            elif kind == 'loop':
                op, tg = ir[1], ir[2]; t = (lk[0], tg)
                if op == 0xe3: a.I('tst\tr9,r9'); brc = 'bt'
                else:
                    a.I('add\t#-1,r9', 'extu.w\tr9,r9')
                    if op == 0xe2: a.I('tst\tr9,r9'); brc = 'bf'
                    else:
                        # LOOPNZ (e0): CW && !ZF ; LOOPZ (e1): CW && ZF
                        self.flag_bit('Z', 'r2')
                        if op == 0xe0: a.I('mov\t#1,r0', 'xor\tr0,r2')
                        a.I('tst\tr9,r9', 'movt\tr3', 'mov\t#1,r0', 'xor\tr0,r3', 'and\tr3,r2', 'tst\tr2,r2'); brc = 'bf'
                self.cond_go(brc, t, fall, inreg, fentry, nm_f, lab)
            elif kind == 'jmp':
                self.go((lk[0], ir[1]), inreg, fentry, nm_f, lab)
            elif kind == 'jmpfar':
                self.imm('r2', ir[1]); self.set_seg(1, 'r2'); self.go((ir[1], ir[2]), inreg, fentry, nm_f, lab)
            elif kind in ('call', 'callfar'):
                if kind == 'callfar':
                    self.ld_g(O['s'] + 4, 'r2'); self.push('r2'); self.imm('r2', ir[1]); self.set_seg(1, 'r2'); nb = 4; t = (ir[1], ir[2])
                else: nb = 2; t = (lk[0], ir[1])
                self.imm('r2', fall[1]); self.push('r2')
                self.call(t, fall, nb, inreg, fentry, nm_f, lab)
                self.go(fall, inreg, fentry, nm_f, lab)
            elif kind == 'callind':
                v, _ = self.get(ir[1], 'r2')
                if v != 'r2': a.I('mov\t%s,r2' % v)
                a.I('mov\tr2,r4')       # (the target)
                self.imm('r2', fall[1]); self.push('r2')
                a.I('mov\tr4,r0'); self.st_g('ip', 'w')
                ts = [t for t in sorted(ind_t.get(lk, ())) if t in fentry]
                self.call_ind(ts, lk, fall, inreg, fentry, nm_f, lab)
                self.go(fall, inreg, fentry, nm_f, lab)
            elif kind == 'callfarind':
                # CALL FAR [m]: the offset, then the segment at m + 2; PS and IP pushed (MAME: the new PS read first)
                b = self.ea(ir[1]); self.rd_mem(b, 1, 'r2')
                a.I('add\t#2,r0'); self.rd_mem(b, 1, 'r3')
                a.I('mov.l\tr2,@-r15', 'mov.l\tr3,@-r15')
                self.ld_g(O['s'] + 4, 'r2'); self.push('r2')
                a.I('mov.l\t@r15+,r3'); self.set_seg(1, 'r3')
                self.imm('r2', fall[1]); self.push('r2')
                a.I('mov.l\t@r15+,r4', 'mov\tr4,r0'); self.st_g('ip', 'w')
                a.I('mov.l\tr12,@-r15')
                done = a.new('d')
                for t in sorted(ind_t.get(lk, ())):
                    if t not in fentry: continue
                    nx = a.new('x')
                    self.imm('r1', t[1]); a.I('cmp/eq\tr1,r4'); a.br('bf', nx)
                    self.imm('r1', t[0]); a.I('cmp/eq\tr1,r3'); a.br('bf', nx)
                    a.lit('r1', 'A_' + nm_f(t)); a.I('jsr\t@r1', 'nop'); a.bra(done); a.lab(nx)
                self.ccall('_v33_call_any'); self.c_after()
                a.lab(done)
                self.ps_check = True
                self.after_call(fall, 4, inreg, fentry, nm_f, lab)
                self.go(fall, inreg, fentry, nm_f, lab)
            elif kind == 'iret':
                self.pop('r2'); a.I('mov.l\tr2,@-r15')
                self.pop('r2'); self.set_seg(1, 'r2')
                self.pop('r4'); a.lit('r1', '_gen_setpsw'); a.I('jsr\t@r1', 'nop')
                a.I('mov.l\t@r15+,r0'); self.st_g('ip', 'w')
                self.ret()
            elif kind == 'jmpind':
                v, _ = self.get(ir[1], 'r2')
                if v != 'r2': a.I('mov\t%s,r2' % v)
                ts = [t for t in sorted(ind_t.get(lk, ())) if t in inreg]
                for t in ts:
                    nx = a.new('j')
                    if t[0] != lk[0]: continue
                    self.imm('r1', t[1]); a.I('cmp/eq\tr1,r2'); a.br('bf', nx); a.bra(lab(t)); a.lab(nx)
                a.I('mov\tr2,r0'); self.st_g('ip', 'w'); self.exit_all()
            elif kind == 'ret':
                self.pop('r0')
                if ir[1]:
                    if ir[1] <= 127: a.I('add\t#%d,r12' % ir[1])
                    else: a.lit('r1', ir[1]); a.I('add\tr1,r12')
                    a.I('extu.w\tr12,r12')
                self.st_g('ip', 'w')
                self.ret()
            elif kind == 'retf':
                self.pop('r2'); a.I('mov\tr2,r0'); self.st_g('ip', 'w')
                self.pop('r2'); self.set_seg(1, 'r2')
                if ir[1]: a.lit('r1', ir[1]); a.I('add\tr1,r12', 'extu.w\tr12,r12')
                a.I('mov.w\t@(%d,gbr),r0' % O['ip'], 'extu.w\tr0,r0')
                self.ret()
            if not self.fell: a.pool(); self.flush_cold()
        # the shared tails
        self.next_block = None
        if self.fell: a.bra('.ex%s' % self.cur)       # (never: the last block cannot fall through)
        a.pool(); self.flush_cold()
        self.dirty = set()
        self.exit_tail()
        if self.uses_irq and not self.shared: self.irq_tail()
        if self.uses_nest and not self.shared: self.nest_tail()
        a.lab('.unwp%s' % name)       # (unwinding after a call: its level off the C stack, nothing stored)
        a.I('add\t#4,r15')
        a.lab('.unw%s' % name)        # (unwinding: nothing stored; T = 1 tells the caller)
        a.I('lds.l\t@r15+,pr', 'rts', 'sett')
        a.pool(); self.flush_cold()
        return layout(a.items, name)

    def flush_cold(self):
        for c in self.cold: self.a.items += c
        if self.cold: self.a.pool()
        self.cold = []; self.cold_at = None
    ISLAND = int(os.environ.get('SHGEN_ISLAND', '230'))
    def island(self):
        """the cold code waiting since a branch to it would soon be out of a bt / bf's reach (254 bytes): placed here,
        jumped over (else the assembler makes each such branch a bt over a bra)"""
        if not self.cold or self.cold_at is None or not self.ISLAND: return
        sz = lambda it: 2 if it[0] in ('i', 'lit', 'br') else 4 if it[0] == 'bra' else 0
        n = sum(sz(it) for it in self.a.items[self.cold_at:]) + sum(sz(it) for c in self.cold for it in c)
        if n < self.ISLAND: return
        over = self.a.new('v'); self.a.bra(over); self.flush_cold(); self.a.lab(over)
    def stub(self, k):
        lin = ((k[0] << 4) + k[1]) & 0xfffff
        d, body = self.dec[k]
        self.stubs[lin] = (k[0], k[1], d.ip, body)
        self.ccall('_S_%05x' % lin)
    def ret(self):
        """a return (r0 = the IP popped, as stored): T = 0, not unwinding"""
        self.a.I('lds.l\t@r15+,pr', 'rts', 'clrt')
    def shared_tails(self):
        """--paged: the three tails every function had its own copy of (.ex, .iq, .ns: nothing in them is the
        function's - they return through the PR the function's entry pushed), once, in RAM: gen_ex, gen_iq, gen_ns"""
        self.cur = 'SH'; Asm.sfx = '_SH'; self.a = Asm(); self.cold = []; self.dirty = set(); self.cold_at = None
        self.exit_tail(); self.a.pool(); self.irq_tail(); self.a.pool(); self.bad_head(); self.nest_tail(); self.a.pool()
        out = []
        for l in layout(self.a.items, 'SH'):
            for k, g in (('.exSH:', '_gen_ex'), ('.iqSH:', '_gen_iq'), ('.nsSH:', '_gen_ns'), ('.bdSH:', '_gen_bad')):
                if l == k: out += ['\t.global\t%s' % g, '%s:' % g]
            out.append(l)
        return out
    def exit_all(self):
        """to the dispatcher (the function's shared tail .ex: the registers to the struct, v33_unwind set, T = 1)"""
        self.clean_all()
        self.a.bra('.ex%s' % self.cur)
    def exit_tail(self):
        a = self.a
        a.lab('.ex%s' % self.cur)
        if self.shared and self.cur != 'SH': a.lit('r1', '_gen_ex'); a.I('jmp\t@r1', 'nop'); return   # (--paged: one tail for all, gen_ex)
        self.sync_out(); a.I('mov\t#1,r0')
        if self.shared: a.I('mov.b\tr0,@(82,gbr)')
        else: a.lit('r1', '_v33_unwind'); a.I('mov.b\tr0,@r1')
        a.I('lds.l\t@r15+,pr', 'rts', 'sett')
    def exit_to(self, t):
        a = self.a
        if t is not None: self.imm('r0', t[1]); self.st_g('ip', 'w')
        self.exit_all()
    def go(self, t, inreg, fentry, nm_f, lab):
        a = self.a
        if t in inreg and t == self.next_block: self.fell = True; return      # (the next block: no jump)
        if t in inreg: a.bra(lab(t)); return
        if t in fentry:     # a tail call: its return is this function's
            a.I('lds.l\t@r15+,pr'); a.lit('r0', 'A_' + nm_f(t)); a.I('jmp\t@r0', 'nop'); return
        self.exit_to(t)
    def cond_go(self, brc, t, fall, inreg, fentry, nm_f, lab):
        a = self.a
        if t in inreg: a.br(brc, lab(t))
        else:
            o = a.new('c'); a.br('bf' if brc == 'bt' else 'bt', o); self.go(t, inreg, fentry, nm_f, lab); a.lab(o)
        self.go(fall, inreg, fentry, nm_f, lab)
    def nest_tail(self):
        """.ns: gen_nest(level r4, PS r5, IP r6) with the registers synced; unwinding: the function returns; else r0"""
        a = self.a
        a.lab('.ns%s' % self.cur)
        a.I('sts\tpr,r3', 'mov.l\tr3,@-r15')
        self.sync_out(); a.jsr('_gen_nest'); a.I('mov\tr0,r2'); self.sync_in()
        a.I('mov.l\t@r15+,r3', 'lds\tr3,pr')
        on = a.new('f')
        self.unw_ld(); a.I('tst\tr0,r0'); a.br('bt', on)
        a.I('lds.l\t@r15+,pr', 'rts', 'sett')
        a.lab(on); a.I('rts', 'mov\tr2,r0')
    def coldasm(self):
        """a fresh Asm for code out of line (the cold paths), its labels numbered on from the function's"""
        t = Asm(); t.n = self.a.n; self.sv = self.a; self.a = t; return t
    def coldend(self):
        t = self.a; self.a = self.sv; self.a.n = t.n; self.cold.append(t.items)
    def irq_point(self, b):
        """V33_IRQ_POINT: the interrupt hold used up, or an interrupt taken (the function's shared .iq: IP from r2)"""
        a = self.a
        ni = a.new('n'); irq = a.new('i'); back = a.new('k')
        if self.count:
            a.I('mov.b\t@(%d,gbr),r0' % O['NI'], 'tst\tr0,r0'); a.br('bf', ni)
            a.I('mov.l\t@(%d,gbr),r0' % O['IA'], 'mov\tr0,r1', 'mov.l\t@(%d,gbr),r0' % O['IC'], 'cmp/hs\tr1,r0')   # (icount >= irq_at)
            a.br('bt', irq)
            a.lab(back)
            t = self.coldasm()
            t.lab(ni); t.I('mov\t#0,r0', 'mov.b\tr0,@(%d,gbr)' % O['NI']); t.bra(back)
        else:
            # (the game build: no_int and the pending flag, v33_irq_flag = the struct's byte 81, in one word)
            a.I('mov.w\t@(%d,gbr),r0' % O['NI'], 'tst\tr0,r0'); a.br('bf', ni)
            a.lab(back)
            t = self.coldasm()
            t.lab(ni); t.I('shlr8\tr0', 'tst\tr0,r0'); t.br('bt', irq)
            t.I('mov\t#0,r0', 'mov.b\tr0,@(%d,gbr)' % O['NI']); t.bra(back)
        t.lab(irq); self.imm('r2', b[1]); t.lit('r1', '_gen_iq' if self.shared else '.iq%s' % self.cur); t.I('jsr\t@r1', 'nop'); t.bra(back)
        self.coldend()
        self.uses_irq = True
    def irq_tail(self):
        """.iq: IF clear - back; else IP (r2) to the struct, v33_irq; unwinding: the function returns (its PR on the
        C stack, T = 1); else back to the point (PR)"""
        a = self.a
        a.lab('.iq%s' % self.cur)
        go = a.new('f')
        a.I('mov.b\t@(%d,gbr),r0' % O['IF'], 'tst\tr0,r0'); a.br('bf', go); a.I('rts', 'nop'); a.lab(go)
        a.I('sts\tpr,r3', 'mov\tr2,r0'); self.st_g('ip', 'w')
        a.I('mov.l\tr3,@-r15')
        self.ccall('_v33_irq')
        a.I('mov.l\t@r15+,r3', 'lds\tr3,pr')
        on = a.new('f')
        self.unw_ld(); a.I('tst\tr0,r0'); a.br('bt', on)
        a.I('lds.l\t@r15+,pr', 'rts', 'sett')
        a.lab(on); a.I('rts', 'nop')
    def count_block(self, b, n):
        """V33_COUNT (the checker's build): past the window's end, stop (IP and the registers to the struct)"""
        a = self.a
        st = a.new('t')
        a.I('mov.l\t@(%d,gbr),r0' % O['ST'], 'mov\tr0,r1', 'mov.l\t@(%d,gbr),r0' % O['IC'], 'cmp/hs\tr1,r0')
        a.br('bt', st)
        a.I('add\t#%d,r0' % n, 'mov.l\tr0,@(%d,gbr)' % O['IC'])
        t = self.coldasm()
        t.lab(st); self.imm('r0', b[1]); self.st_g('ip', 'w'); self.exit_all()
        self.coldend()
        if self.count2:      # (--count2: the same count again on v33_icount2: its cost measured as the difference)
            st2 = a.new('t')
            a.I('mov.l\t@(%d,gbr),r0' % O['ST2'], 'mov\tr0,r1', 'mov.l\t@(%d,gbr),r0' % O['IC2'], 'cmp/hs\tr1,r0')
            a.br('bt', st2)
            a.I('add\t#%d,r0' % n, 'mov.l\tr0,@(%d,gbr)' % O['IC2'])
            t = self.coldasm(); t.lab(st2); self.imm('r0', b[1]); self.st_g('ip', 'w'); self.exit_all(); self.coldend()
    def c_after(self):
        """after a C call that may run V33 code: T = v33_unwind, r0 = the IP (as a generated function returns)"""
        a = self.a
        self.unw_ld(); a.I('cmp/pl\tr0', 'mov.w\t@(%d,gbr),r0' % O['ip'], 'extu.w\tr0,r0')
    def call(self, t, fall, nb, inreg, fentry, nm_f, lab):
        """V33_CALL_T: SP after the push (the level, less nb) on the C stack, the call; back: T = unwinding, r0 = IP"""
        a = self.a
        self.ps_check = not (t in fentry and t in self.ps_safe)
        if t in fentry:
            a.lit('r1', 'A_' + nm_f(t)); a.I('jsr\t@r1', 'mov.l\tr12,@-r15')
        else:
            a.I('mov.l\tr12,@-r15')
            self.imm('r2', t[1]); a.I('mov\tr2,r0'); self.st_g('ip', 'w')
            self.ccall('_v33_call_any'); self.c_after()
        self.after_call(fall, nb, inreg, fentry, nm_f, lab)
    def call_ind(self, ts, lk, fall, inreg, fentry, nm_f, lab):
        """an indirect call (the target in r4): the targets the traces saw, by binary search; else v33_call_any"""
        a = self.a
        self.ps_check = True
        a.I('mov.l\tr12,@-r15')
        done = a.new('d'); other = a.new('y')
        ts = sorted(t[1] for t in ts if t[0] == lk[0])
        nm = dict((t, nm_f((lk[0], t))) for t in ts)
        def tree(lo, hi):
            if hi - lo <= 2:
                for t in ts[lo:hi]:
                    nx = a.new('x')
                    self.imm('r1', t); a.I('cmp/eq\tr1,r4'); a.br('bf', nx)
                    a.lit('r1', 'A_' + nm[t]); a.I('jsr\t@r1', 'nop'); a.bra(done); a.lab(nx)
                a.bra(other); return
            m = (lo + hi) // 2; right = a.new('h')
            self.imm('r1', ts[m]); a.I('cmp/hs\tr1,r4'); a.br('bt', right)       # (r4 >= ts[m]: the upper half)
            tree(lo, m); a.lab(right); tree(m, hi)
        if len(ts) > 3:
            # (many: the last target this call went to, kept beside it - a hit calls it straight; else the global table
            # of the functions, gen_find - r4 IP, r3 PS -> r1 - and the slot remembers it)
            Gen.nic += 1; ic = '_gen_ic%d' % Gen.nic; Gen.icdata.append(ic); miss = a.new('m')
            a.lit('r1', ic); a.I('mov.l\t@r1,r0', 'cmp/eq\tr0,r4'); a.br('bf', miss)
            a.I('mov.l\t@(4,r1),r1', 'jsr\t@r1', 'nop'); a.bra(done)
            t = self.coldasm(); t.lab(miss)
            self.imm('r3', lk[0]); t.lit('r1', '_gen_find'); t.I('jsr\t@r1', 'nop', 'tst\tr1,r1'); t.br('bt', other)
            t.lit('r2', ic); t.I('mov.l\tr4,@r2', 'mov.l\tr1,@(4,r2)', 'jsr\t@r1', 'nop'); t.bra(done)
            self.coldend()
        elif ts: tree(0, len(ts))
        a.lab(other)
        self.ccall('_v33_call_any'); self.c_after()
        a.lab(done)
        self.after_call(fall, 2, inreg, fentry, nm_f, lab)
    def after_call(self, fall, nb, inreg, fentry, nm_f, lab):
        """V33_CALL_T after the call: unwinding (T) - return; back elsewhere - the nested dispatcher (gen_nest), then the
        place checked again (or another known return place); else V33_EXIT_NF"""
        a = self.a
        a.cat('aftercall')
        bad = a.new('w'); ok = a.new('g'); unw = a.new('u')
        if self.shared: return self.after_call_shared(fall, nb, inreg, lab, bad, ok)
        a.br('bt', unw)
        self.imm('r1', fall[1]); a.I('cmp/eq\tr1,r0'); a.br('bf', bad)
        if self.ps_check:
            a.I('mov.l\t@(%d,gbr),r0' % (O['s'] + 4)); self.imm('r1', fall[0]); a.I('cmp/eq\tr1,r0'); a.br('bf', bad)
        a.I('add\t#4,r15')
        a.lab(ok)
        t = self.coldasm()
        t.lab(unw); t.I('add\t#4,r15', 'lds.l\t@r15+,pr', 'rts', 'sett')
        t.lab(bad)
        t.I('mov.l\t@r15+,r4', 'add\t#%d,r4' % nb, 'extu.w\tr4,r4')
        self.imm('r5', fall[0]); self.imm('r6', fall[1]); t.lit('r1', '_gen_ns' if self.shared else '.ns%s' % self.cur); t.I('jsr\t@r1', 'nop')
        t.I('tst\tr0,r0'); t.br('bf', ok)          # (gen_nest: 1 when back at the place)
        self.uses_nest = True
        alts = [x for x in self.fi_alt(fall) if x in inreg]
        if alts:
            t.I('mov.w\t@(%d,gbr),r0' % O['ip'], 'extu.w\tr0,r2', 'mov.l\t@(%d,gbr),r0' % (O['s'] + 4), 'mov\tr0,r3')
            for x in alts:
                nx = t.new('q')
                self.imm('r1', x[0]); t.I('cmp/eq\tr1,r3'); t.br('bf', nx)
                self.imm('r1', x[1]); t.I('cmp/eq\tr1,r2'); t.br('bf', nx); t.bra(lab(x)); t.lab(nx)
        self.exit_all()
        self.coldend()

    def after_call_shared(self, fall, nb, inreg, lab, bad, ok):
        """--paged (docs/37): the call's two cold ways - unwinding, back at another place - through one routine in RAM,
        gen_bad: a call site keeps only the jump to it, its place as two words after it, and what follows the nested
        dispatcher. (Each site had 40 bytes of this: 6,900 sites.) T goes to gen_bad as the callee left it."""
        a = self.a
        a.br('bt', bad)
        self.imm('r1', fall[1]); a.I('cmp/eq\tr1,r0'); a.br('bf', bad)
        if self.ps_check:
            a.I('mov.l\t@(%d,gbr),r0' % (O['s'] + 4)); self.imm('r1', fall[0]); a.I('cmp/eq\tr1,r0'); a.br('bf', bad)
        a.I('add\t#4,r15')
        a.lab(ok)
        t = self.coldasm()
        t.lab(bad)
        t.lit('r1', '_gen_bad'); t.I('jsr\t@r1', 'mov\t#%d,r4' % nb, '.word\t0x%04x' % fall[1], '.word\t0x%04x' % fall[0])
        t.I('tst\tr0,r0'); t.br('bf', ok)          # (gen_nest: 1 when back at the place)
        self.uses_nest = True
        alts = [x for x in self.fi_alt(fall) if x in inreg]
        if alts:
            t.I('mov.w\t@(%d,gbr),r0' % O['ip'], 'extu.w\tr0,r2', 'mov.l\t@(%d,gbr),r0' % (O['s'] + 4), 'mov\tr0,r3')
            for x in alts:
                nx = t.new('q')
                self.imm('r1', x[0]); t.I('cmp/eq\tr1,r3'); t.br('bf', nx)
                self.imm('r1', x[1]); t.I('cmp/eq\tr1,r2'); t.br('bf', nx); t.bra(lab(x)); t.lab(nx)
        self.exit_all()
        self.coldend()
    def bad_head(self):
        """gen_bad (the shared tails, before .ns - it falls into it). From a call site's cold path: jsr, with nb in r4
        from the delay slot, then two words: the place's IP and PS. T set: unwinding - the function returns (the level
        the site kept and the function's PR off the C stack). Else the level into r4, the place into r5 / r6, PR past
        the words: the nested dispatcher (.ns), which returns to the site with r0."""
        a = self.a
        a.lab('.bu%s' % self.cur); a.I('add\t#4,r15', 'lds.l\t@r15+,pr', 'rts', 'sett')
        a.lab('.bd%s' % self.cur)
        a.br('bt', '.bu%s' % self.cur)
        a.I('sts\tpr,r3', 'mov.w\t@r3+,r6', 'mov.w\t@r3+,r5', 'extu.w\tr6,r6', 'extu.w\tr5,r5', 'lds\tr3,pr',
            'mov.l\t@r15+,r3', 'add\tr4,r3', 'extu.w\tr3,r4')

# --------------------------------------------------------------------------------------------------------- main
def main():
    a = sys.argv[1:]
    rom_dir, out, pre = a[0], a[1], a[2]
    count = '--count' in a
    cfuncs = set()
    if '--cfuncs' in a: cfuncs = set(l.split()[-1] for l in open(a[a.index('--cfuncs') + 1]) if l.strip())
    # --hot <list>: these functions in .text (the Saturn's build links it to RAM-H), the rest in .text.cold (the cart);
    # (a jump into another function goes through a literal, so any split links)
    hot = None
    if '--hot' in a: hot = set(l.split()[-1].lstrip('_') for l in open(a[a.index('--hot') + 1]) if l.strip())
    # --paged (with --hot): the functions not in the list are pieces of a store (section .pg.code: a header, the code,
    # the places of its own addresses in it) that pg.c copies into RAM when one is called - each has a veneer A_<name>
    # in .text (16 bytes: its number, a jump to where it is, or to pg_fault); the resume entries are a table in the
    # store (blocks of 31 + two sums, tools/v33/pgsum.py); no F_ / R_ entries (R-Type Leo Saturn docs/35)
    paged = '--paged' in a
    # --far <list> (with --paged): these pieces are not in the store's first part (the cart) but after the resume table
    # (section .pg.far: a file left on the CD, read when one is called - functions no recorded run has ever called)
    far = set(l.split()[-1].lstrip('_') for l in open(a[a.index('--far') + 1]) if l.strip()) if '--far' in a else set()
    xargs = [rom_dir, out + '_x.c', pre, '--blocks', '--funcs-only']
    for o in ('--idle', '--ss', '--open'):
        if o in a: xargs += [o, a[a.index(o) + 1]]
    if '--exit-dead' in a: xargs.append('--exit-dead')
    if '--no-iret-entries' in a: xargs.append('--no-iret-entries')
    if '--exit-dead-old' in a: xargs.append('--exit-dead-old')      # (the rule before docs/31: a test)
    sys.argv = ['xlat.py'] + xargs
    xlat.main()
    an = xlat.ANALYSIS[0]
    ctext = open(out + '_x.c').read()
    rom = xlat.Rom(rom_dir)
    g = Gen(an, dict(count=count, count2='--count2' in a, wrap='--wrap' in a)); g.rom = rom; g.fi_alt = an['fi']['alt_ret']
    g.shared = paged
    # --vsites <list>: the instructions that write the M92's VRAM (MAME's runs, rtwork/vsites; first field a linear
    # address in hex) - their writes raise gm_vgen[] (docs/27)
    g.vsites = set(int(l.split()[0], 16) for l in open(a[a.index('--vsites') + 1]) if l.strip()) if '--vsites' in a else set()
    # --psites <list>: the instructions that write the palette (0xF8800-0xF8FFF): they raise gm_pgen (docs/28)
    g.psites = set(int(l.split()[0], 16) for l in open(a[a.index('--psites') + 1]) if l.strip()) if '--psites' in a else set()
    fi = an['fi']
    def nm_f(k): return 'F_%05x_%04x' % (((k[0] << 4) + k[1]) & 0xfffff, k[0])
    def lab(k): return '.L%05x_%04x' % (((k[0] << 4) + k[1]) & 0xfffff, k[0])
    info = dict(nm_f=nm_f, lab=lab)
    # (a function returns with PS as it was unless it, or a function it jumps on to, has a far jump or return, or an
    # instruction in C: then its callers check PS after it, as xlat's do)
    dec = an['dec']; blocks = an['blocks']
    bad = set(); jumps = {}
    for f in sorted(fi['fentry']) + fi['pseudo']:
        for b in fi['regions'][f]:
            seq = blocks[b][0]
            for k in seq:
                ir = decode(rom, k[0], k[1])[0]
                if dec[k][1] is None or ir is None or ir[0] in ('jmpfar', 'retf', 'iret', 'movtoseg', 'popseg') and (ir[0] not in ('movtoseg', 'popseg') or ir[1] == 1):
                    bad.add(f)
            last = dec[seq[-1]][0]
            nx = list(last.targets) if last.kind in ('jcc', 'jmp') else []
            if last.kind == 'seq' or last.kind == 'jcc': nx.append((seq[-1][0], last.ip))
            if last.kind == 'ind' and not getattr(last, 'indcall', False): bad.add(f)
            for t in nx:
                if t in fi['fentry'] and t not in fi['regions'][f]: jumps.setdefault(f, set()).add(t)
    ch = True
    while ch:
        ch = False
        for f, ts in jumps.items():
            if f not in bad and ts & bad: bad.add(f); ch = True
    g.ps_safe = set(fi['fentry']) - bad
    asm = ['! generated by tools/v33/shgen.py from R-Type Leo\'s program ROM: do not commit (game data)']
    if paged:
        asm += ['\t.section\t.pg.code,"ax",@progbits', '\t.align\t2', '\t.global\t_pg_store', '_pg_store:']
        asm += ['\t.section\t.pg.far,"ax",@progbits', '\t.align\t2', '_pg_far:']
    asm += ['\t.text', '\t.align\t2']
    pidx = {}; fidx = {}
    sect_of = lambda f: '.text' if hot is None or nm_f(f) in hot else '.text.cold'
    done = []; left = []; why = {}
    for f in sorted(fi['fentry']) + fi['pseudo']:
        name = nm_f(f)
        if name in cfuncs: left.append(f); continue
        g.cur = name
        try:
            text = g.function(f, name, fi['regions'][f], info)
        except Unsupported as u:
            left.append(f); why[str(u)] = why.get(str(u), 0) + 1; continue
        # the C entries: F_<name> (from C: registers from the struct) and R_<name> (resume)
        rel = LAYOUT_REL.pop(name, [])
        if paged and sect_of(f) != '.text':
            if name in far: fidx[name] = len(fidx)
            else: pidx[name] = len(pidx)
            assert text[0] == 'A_%s:' % name
            asm += ['\t.section\t%s,"ax",@progbits' % ('.pg.far' if name in far else '.pg.code'), '\t.align\t2', 'P_%s:' % name, '\t.word\tPGID_%s, %d' % (name, len(rel)),
                    '\t.long\tPE_%s - PC_%s' % (name, name), '\t.long\t0, 0', 'PC_%s:' % name, 'E_%s:' % name] + text[1:] + ['\t.align\t2']
            asm += ['\t.word\t%s - PC_%s' % (l, name) for l in rel] + ['\t.align\t2', 'PE_%s:' % name]
            done.append(f); continue
        if hot is not None: asm.append('\t.section\t%s,"ax",@progbits' % sect_of(f) if sect_of(f) != '.text' else '\t.text')
        if not paged:
            asm += ['\t.global\t_%s' % name, '_%s:' % name, '\tmov.l\t.ta%s,r1' % name, '\tmov.l\t.tg%s,r0' % name, '\tjmp\t@r0', '\tnop',
                    '\t.align\t2', '.ta%s:\t.long\tA_%s' % (name, name), '.tg%s:\t.long\t_gen_enter' % name]
        asm += text + ['\t.align\t2']
        done.append(f)
    # resuming a block (the dispatcher, v33_resume): R_<block> enters it through gen_enter_res, in a section of its own
    # (cold: the Saturn's build may put it in the low work RAM)
    asmset = set(nm_f(f) for f in done)
    res_of = {}
    for f in sorted(fi['fentry']) + fi['pseudo']:
        for b in fi['regions'][f]: res_of.setdefault(b, f)
    # the functions by PS:IP for indirect calls (shgen_rt.s gen_find): open addressing, no wrap (spare slots after)
    HB = 12; tab = [None] * ((1 << HB) + 64)      # (4,096 places: 2,048 until docs/37's coverage passed 2,048 subroutines; shgen_rt.s .hmask)
    for f in sorted(fi['fentry']):
        if nm_f(f) not in asmset and f not in left: pass
        h = ((f[1] >> 1) ^ (f[0] >> 8)) & ((1 << HB) - 1)
        while tab[h] is not None: h += 1
        tab[h] = f
    asm += ['\t.section\t.rodata', '\t.align\t2', '\t.global\t_gen_ftab', '_gen_ftab:']
    for e in tab:
        asm.append('\t.long\t0xffffffff, 0' if e is None else '\t.long\t0x%04x%04x, A_%s' % (e[0], e[1], nm_f(e)))
    asm += ['\t.data', '\t.align\t2']      # (the indirect calls' last targets: IP, A_ entry)
    for ic in Gen.icdata: asm.append('%s:\t.long\t0xffffffff, 0' % ic)
    asm.append('\t.text')
    if paged:
        asm += ['\t.text', '\t.align\t2'] + g.shared_tails() + ['\t.align\t2']; LAYOUT_REL.pop('SH', None)
        ncart = len(pidx)
        for name, i in fidx.items(): pidx[name] = ncart + i      # (the far pieces' numbers follow the cart's)
        asm += ['\t.set\tPGID_%s, %d' % (name, i) for name, i in pidx.items()]
        # the veneers (16 bytes each, a cache line): mov.w id,r1 / mov.l target,r0 / jmp @r0 / nop; the target; the id
        asm += ['\t.balign\t16', '\t.global\t_pg_ven', '_pg_ven:']
        for name, i in sorted(pidx.items(), key=lambda x: x[1]):
            asm += ['A_%s:\t.word\t0x9104, 0xd001, 0x402b, 0x0009' % name, '\t.long\t_pg_fault', '\t.word\t%d, 0' % i]
        # the resume entries: PS, IP, then a core function's address or 0x8000 + the piece and the place in it
        ents = [(b, f) for b, f in sorted(res_of.items()) if nm_f(f) in asmset]
        asm += ['\t.section\t.pg.code,"ax",@progbits', '\t.align\t2', '_pg_res:']
        for n, (b, f) in enumerate(ents):
            l = lab(b) + '_' + nm_f(f)
            if nm_f(f) in pidx: asm.append('\t.word\t0x%04x, 0x%04x, 0x%04x, %s - PC_%s' % (b[0], b[1], 0x8000 + pidx[nm_f(f)], l, nm_f(f)))
            else: asm += ['\t.word\t0x%04x, 0x%04x' % (b[0], b[1]), '\t.long\t%s' % l]
            if n % 31 == 30: asm.append('\t.long\t0, 0')
        if len(ents) % 31:
            asm += ['\t.long\t0xffffffff, 0'] * (31 - len(ents) % 31) + ['\t.long\t0, 0']
        asm += ['_pg_res_end:', '\t.section\t.pg.far,"ax",@progbits', '\t.align\t2', '_pg_end:']
        # the tables in RAM: each piece's address in the store (as linked), the parts' ends
        asm += ['\t.section\t.rodata', '\t.align\t2', '\t.global\t_pg_at, _pg_n, _pg_ncart, _pg_nres, _pg_res_at, _pg_far_at', '_pg_at:']
        asm += ['\t.long\tP_%s' % name for name, i in sorted(pidx.items(), key=lambda x: x[1])] + ['\t.long\t_pg_end']
        asm += ['_pg_n:\t.long\t%d' % len(pidx), '_pg_ncart:\t.long\t%d' % ncart, '_pg_nres:\t.long\t%d' % len(ents), '_pg_res_at:\t.long\t_pg_res', '_pg_far_at:\t.long\t_pg_far', '\t.text']
    asm.append('\t.section\t.text.res,"ax",@progbits')
    nres = 0
    for b, f in sorted(res_of.items()):
        if paged: break
        if nm_f(f) not in asmset: continue
        rn = 'R_%05x_%04x' % (((b[0] << 4) + b[1]) & 0xfffff, b[0]); nres += 1
        asm += ['\t.align\t2', '\t.global\t_%s' % rn, '_%s:' % rn, '\tmov.l\t.ra%d,r1' % nres, '\tmov.l\t.rb%d,r0' % nres, '\tjmp\t@r0', '\tnop',
                '\t.align\t2', '.ra%d:\t.long\t%s' % (nres, lab(b) + '_' + nm_f(f)), '.rb%d:\t.long\t_gen_enter_res' % nres]
    asm.append('\t.text')
    # the functions left in C, called from the generated code: A_<name> stores the registers, calls F_<name>, loads them
    for f in left:
        name = nm_f(f)
        asm += ['A_%s:' % name, '\tmov.l\t.cw%s,r2' % name, '\tmov.l\t.cx%s,r1' % name, '\tjmp\t@r1', '\tnop', '\t.align\t2',
                '.cw%s:\t.long\t_%s' % (name, name), '.cx%s:\t.long\t_gen_cwrap' % name]
    open(out + '.s', 'w').write('\n'.join(asm) + '\n')
    # the C side: the functions left in C, the stubs, the tables
    asmset = set(nm_f(f) for f in done)
    c = ctext
    # (each function's text: from its "#if !defined(V33_FULLCOPY)" to its closing brace)
    parts = re.split(r'(?=\n#if !defined\(V33_FULLCOPY\) && !defined\(V33_GLOBAL\)\n#undef BLOCK_LOAD\n#undef BLOCK_STORE\n#define BLOCK_LOAD)', c)
    head, body = parts[0], parts[1:]
    keep = []
    for p in body:
        m = re.search(r'static void (F_\w+)\(void\) \{ BLOCK_DECL;', p)
        if m and m.group(1) in asmset:
            # (drop the function; keep what follows its closing brace - the tables after the last one)
            end = re.search(r'\n\}\n', p[m.end():])
            rest = p[m.end() + end.end():] if end else ''
            keep.append(rest); continue
        keep.append(p)
    c = head + '\n'.join(keep)
    for n in asmset: c = c.replace('static void %s(void);' % n, 'void %s(void);' % n)
    c = c.replace('static void F_', 'void F_')        # (the functions left in C: called from the generated code too)
    # the tables: the resume entries of the generated functions are R_<name>
    def fix_res(m):
        n = m.group(3)
        if n not in asmset: return m.group(0)
        ps, ip = int(m.group(1), 16), int(m.group(2), 16)
        return '{%s, %s, R_%05x_%04x}' % (m.group(1), m.group(2), ((ps << 4) + ip) & 0xfffff, ps)
    i = c.index('\nconst struct v33_fn { uint16_t ps, ip; void (*f)(void); } v33_fn[]')
    c = c[:i] + '\n' + ''.join('void %s(void);\n' % n for n in sorted(asmset)) + ''.join('void R_%05x_%04x(void);\n' % ((((b[0] << 4) + b[1]) & 0xfffff), b[0]) for b, f in sorted(res_of.items()) if nm_f(f) in asmset) + c[i:]
    i = c.index('const struct v33_fn v33_res[]')
    c = c[:i] + re.sub(r'\{(0x[0-9a-f]+), (0x[0-9a-f]+), (F_\w+)\}', fix_res, c[i:])
    if paged:      # (the two tables are the store's and gen_ftab: rt_run.c V33_PAGED)
        for t in ('const struct v33_fn { uint16_t ps, ip; void (*f)(void); } v33_fn[] = {', 'const struct v33_fn v33_res[] = {'):
            i = c.index(t); j = c.index('\n};', i)
            c = c[:i] + c[j + 4:]
    stubs = ['\n/* the instructions done in C (shgen.py) */']
    for lin, (ps, ip, nip, b) in sorted(g.stubs.items()):
        stubs.append('void S_%05x(void) { struct v33_state v33 = *G; m_ip = 0x%04x; { %s } G->ip = v33.ip; G->CarryVal = v33.CarryVal; G->OverVal = v33.OverVal; G->AuxVal = v33.AuxVal; G->SignVal = v33.SignVal; G->ZeroVal = v33.ZeroVal; G->ParityVal = v33.ParityVal;}' % (lin, nip, b))
    # (the stubs work on the struct: the registers there, the flags in the local copy)
    i = c.index('\n/* the subroutines */')
    c = c[:i] + '\n#if !defined(V33_FULLCOPY) && !defined(V33_GLOBAL)\n#undef BLOCK_LOAD\n#undef BLOCK_STORE\n#define BLOCK_LOAD do { v33 = *G; } while (0)\n#define BLOCK_STORE do { *G = v33; } while (0)\n#endif\n' + '\n'.join(stubs) + '\n' + c[i:]
    open(out + '_c.c', 'w').write(c)
    print('shgen: %d functions as SH-2 code, %d left in C, %d instructions in C' % (len(done), len(left), len(g.stubs)), sorted(why.items(), key=lambda x: -x[1])[:15])

if __name__ == '__main__':
    main()
