#!/usr/bin/env python3
"""xlat.py - R-Type Leo's V33 program translated to C (R-Type Leo Saturn, docs/03).

Each instruction becomes C that does what MAME's nec core does (mame/necinstr.hxx): the same flag values, the same
memory accesses in the same order, with the decoding (ModRM, displacements, immediates) done here. An instruction it
does not translate becomes a call of v33_fallback() (MAME's core, on the PC).

  xlat.py <rom folder> <out.c> <prefix> [--blocks]

<prefix>.pcs: the instruction addresses to translate, one "PS:IP" (hex) a line; <prefix>.flow: how each was reached in
MAME's traces (tools/v33/pcs.py makes both).
Every instruction is a function of its own, I_<linear>_<ps>() (for the instruction-by-instruction check,
tools/v33/xcheck), in the table v33_ins. With --blocks the instructions are also cut into blocks: a block starts where
the traces entered an instruction other than by running on from the one before it (a jump, a call, a return, an
interrupt) or where a jump in the list leads, and ends at a jump, a call, a return or the next block's start. A block
works on local copies of the state (rt.h's BLOCK_ENTER), in the table v33_blk.
"""
import sys, os, re

WN = ['AW', 'CW', 'DW', 'BW', 'SP', 'BP', 'IX', 'IY']
BREG = [0, 2, 4, 6, 1, 3, 5, 7]          # ModRM's byte register field -> AL AH CL CH DL DH BL BH index (AL CL DL BL AH CH DH BH)
SEGN = ['DS1', 'PS', 'SS', 'DS0']

class Rom:
    def __init__(self, folder):
        def rd(n): return open(folder + '/' + n, 'rb').read()
        h0, l0, h1, l1 = rd('rtl_-h0-c.ic28'), rd('rtl_-l0-c.ic25'), rd('rtl_-h1-.ic27'), rd('rtl_-l1-.ic26')
        m = bytearray(b'\xff' * 0x100000)
        m[0:0x80000:2] = l0; m[1:0x80000:2] = h0; m[0x80000:0xc0000:2] = l1; m[0x80001:0xc0000:2] = h1
        m[0xffff0:0x100000] = m[0x7fff0:0x80000]
        self.m = m

class Untranslated(Exception):
    pass

def s8(v): return v - 256 if v & 0x80 else v
def s16(v): return v - 65536 if v & 0x8000 else v

class Dec:
    """the instruction at PS:IP, decoded and emitted as C"""
    def __init__(self, rom, ps, ip):
        self.rom, self.ps, self.ip0, self.ip = rom, ps, ip, ip
        self.prefix = None             # a segment prefix: its register index
        self.kind = 'seq'              # seq / jmp / jcc / call / ret / ind / irq / fallback
        self.targets = []              # (ps, ip) the code can go to (besides the next instruction)
        self.code = []
    def lin(self, ip=None): return ((self.ps << 4) + (self.ip if ip is None else ip)) & 0xfffff
    def fetch(self):
        b = self.rom.m[self.lin()]; self.ip = (self.ip + 1) & 0xffff; return b
    def fetchw(self):
        lo = self.fetch(); return lo | (self.fetch() << 8)
    def emit(self, s): self.code.append(s)

    # the effective address (MAME's necea.h): emits eo / ea locals
    def ea(self, modrm):
        mod, rm = modrm >> 6, modrm & 7
        base = {0: ('m_w[BW] + m_w[IX]', 'DS0'), 1: ('m_w[BW] + m_w[IY]', 'DS0'), 2: ('m_w[BP] + m_w[IX]', 'SS'),
                3: ('m_w[BP] + m_w[IY]', 'SS'), 4: ('m_w[IX]', 'DS0'), 5: ('m_w[IY]', 'DS0'), 6: ('m_w[BP]', 'SS'), 7: ('m_w[BW]', 'DS0')}
        if mod == 0 and rm == 6:
            off = '0x%04x' % self.fetchw(); seg = 'DS0'
        else:
            off, seg = base[rm]
            if mod == 1: d = s8(self.fetch()); off = '%s + (%d)' % (off, d)
            elif mod == 2: d = s16(self.fetchw()); off = '%s + (%d)' % (off, d)
        # (XLAT_EACHK=1, docs/32: a check of shgen.py's rule that one register plus a displacement of a byte never
        # passes 64 KB - v33_eachk(PS:IP) where it does; ghost.cpp counts them over a whole run)
        if os.environ.get('XLAT_EACHK') and mod == 1 and rm >= 4:
            self.emit('{ extern void v33_eachk(uint32_t); if ((uint32_t)(%s) > 0xffffu) v33_eachk(0x%04x%04xu); }' % (off, self.ps, self.ip0))
        segexp = ('((uint32_t)m_s[%s] << 4)' % SEGN[self.prefix]) if self.prefix is not None else ('((uint32_t)m_s[%s] << 4)' % seg)
        self.emit('uint16_t eo = (uint16_t)(%s); uint32_t ea = %s + eo; (void)eo;' % (off, segexp))
    def def_base(self, seg):        # MAME's DefaultBase(): the prefix replaces DS0 and SS
        if self.prefix is not None and seg in ('DS0', 'SS'): return '((uint32_t)m_s[%s] << 4)' % SEGN[self.prefix]
        return '((uint32_t)m_s[%s] << 4)' % seg

    # the r/m operand (MAME's GetRMByte / GetRMWord / PutbackRM...)
    def rm_read(self, modrm, w):
        if modrm >= 0xc0: return ('m_w[%d]' % (modrm & 7)) if w else ('GB(%d)' % BREG[modrm & 7])
        self.ea(modrm); return 'rw(ea)' if w else 'rb(V33_WRAP(ea))'
    def rm_put(self, modrm, w, val):  # after rm_read (the EA is computed)
        if modrm >= 0xc0: return ('m_w[%d] = (uint16_t)(%s);' % (modrm & 7, val)) if w else ('SB(%d, (uint8_t)(%s));' % (BREG[modrm & 7], val))
        return ('ww(ea, (uint16_t)(%s));' % val) if w else ('wb(V33_WRAP(ea), (uint8_t)(%s));' % val)
    def rm_write_only(self, modrm, w, val):  # PutRMByte / PutRMWord (computes the EA itself)
        if modrm >= 0xc0: return self.rm_put(modrm, w, val)
        self.ea(modrm); return self.rm_put(modrm, w, val)
    def reg(self, modrm, w): return ('m_w[%d]' % ((modrm >> 3) & 7)) if w else ('GB(%d)' % BREG[(modrm >> 3) & 7])
    def reg_put(self, modrm, w, val):
        r = (modrm >> 3) & 7
        return ('m_w[%d] = (uint16_t)(%s);' % (r, val)) if w else ('SB(%d, (uint8_t)(%s));' % (BREG[r], val))

    def decode(self):
        op = self.fetch()
        while op in (0x26, 0x2e, 0x36, 0x3e):
            self.prefix = {0x26: 0, 0x2e: 1, 0x36: 2, 0x3e: 3}[op]; op = self.fetch()
        self.op = op
        e = self.emit
        alu = ['ADD', 'OR', 'ADC', 'SBB', 'AND', 'SUB', 'XOR', 'CMP']
        def alu_body(i, w):
            m = alu[i]; sz = 'W' if w else 'B'
            if m in ('ADC', 'SBB'): return 'src += CF; %s%s' % ('ADD' if m == 'ADC' else 'SUB', sz)
            if m == 'CMP': return 'SUB' + sz
            return m + sz
        if op < 0x40 and (op & 7) < 6:
            i, f = op >> 3, op & 7
            w = f & 1
            if f < 4:
                modrm = self.fetch()
                if f < 2:   # r/m, reg
                    e('uint32_t src = %s;' % self.reg(modrm, w)); e('uint32_t dst = %s;' % self.rm_read(modrm, w))
                    e(alu_body(i, w) + ';')
                    if alu[i] != 'CMP': e(self.rm_put(modrm, w, 'dst'))
                else:       # reg, r/m
                    e('uint32_t dst = %s;' % self.reg(modrm, w)); e('uint32_t src = %s;' % self.rm_read(modrm, w))
                    e(alu_body(i, w) + ';')
                    if alu[i] != 'CMP': e(self.reg_put(modrm, w, 'dst'))
            else:
                if w: e('uint32_t src = 0x%04x; uint32_t dst = m_w[AW];' % self.fetchw())
                else: e('uint32_t src = 0x%02x; uint32_t dst = GB(0);' % self.fetch())
                e(alu_body(i, w) + ';')
                if alu[i] != 'CMP': e('m_w[AW] = (uint16_t)dst;' if w else 'SB(0, (uint8_t)dst);')
            return
        if op in (0x06, 0x0e, 0x16, 0x1e): e('PUSH(m_s[%d]);' % ((op >> 3) & 3)); return
        if op in (0x27, 0x2f):      # DAA / DAS: MAME's ADJ4(6, 0x60) / ADJ4(-6, -0x60)
            p1, p2 = ('6', '0x60') if op == 0x27 else ('-6', '-0x60')
            e('if (AF || ((GB(0) & 0xf) > 9)) { uint16_t tmp = (uint16_t)(GB(0) + (%s)); SB(0, (uint8_t)tmp); m_AuxVal = 1; m_CarryVal |= tmp & 0x100; }' % p1)
            e('if (CF || (GB(0) > 0x9f)) { SB(0, (uint8_t)(GB(0) + (%s))); m_CarryVal = 1; }' % p2)
            e('SetSZPF_Byte(GB(0));'); return
        if op in (0x37, 0x3f):      # AAA / AAS: MAME's ADJB
            if op == 0x37: p1, p2 = '6', '((GB(0) > 0xf9) ? 2 : 1)'
            else: p1, p2 = '-6', '((GB(0) < 6) ? -2 : -1)'
            e('if (AF || ((GB(0) & 0xf) > 9)) { SB(0, (uint8_t)(GB(0) + (%s))); SB(1, (uint8_t)(GB(1) + %s)); m_AuxVal = 1; m_CarryVal = 1; } else { m_AuxVal = 0; m_CarryVal = 0; }' % (p1, p2))   # (MAME: AH's step from AL after its step)
            e('SB(0, GB(0) & 0x0f);'); return
        if op in (0x07, 0x17, 0x1f):
            e('POPV(m_s[%d]);' % ((op >> 3) & 3))
            if op == 0x17: e('m_no_interrupt = 1;')
            return
        if 0x40 <= op < 0x50:
            r = op & 7; inc = op < 0x48
            e('{ unsigned tmp = m_w[%d]; unsigned tmp1 = tmp %s 1; m_OverVal = (tmp == 0x%s); SetAF(tmp1, tmp, 1); SetSZPF_Word(tmp1); m_w[%d] = (uint16_t)tmp1; }'
              % (r, '+' if inc else '-', '7fff' if inc else '8000', r))
            return
        if 0x50 <= op < 0x58: e('PUSH(m_w[%d]);' % (op & 7)); return
        if 0x58 <= op < 0x60: e('{ uint16_t t; POPV(t); m_w[%d] = t; }' % (op & 7)); return
        if op == 0x60:
            e('{ unsigned tmp = m_w[SP]; PUSH(m_w[AW]); PUSH(m_w[CW]); PUSH(m_w[DW]); PUSH(m_w[BW]); PUSH(tmp); PUSH(m_w[BP]); PUSH(m_w[IX]); PUSH(m_w[IY]); }'); return
        if op == 0x61:
            e('{ uint16_t t; POPV(t); m_w[IY] = t; POPV(t); m_w[IX] = t; POPV(t); m_w[BP] = t; POPV(t); POPV(t); m_w[BW] = t; POPV(t); m_w[DW] = t; POPV(t); m_w[CW] = t; POPV(t); m_w[AW] = t; }'); return
        if op == 0x68: e('PUSH(0x%04x);' % self.fetchw()); return
        if op == 0x6a: e('PUSH(0x%04x);' % (s8(self.fetch()) & 0xffff)); return
        if op in (0x69, 0x6b):
            modrm = self.fetch()
            e('uint32_t dst = %s; uint32_t src = %s;' % (self.reg(modrm, 1), self.rm_read(modrm, 1)))
            imm = self.fetchw() if op == 0x69 else (s8(self.fetch()) & 0xffff)
            e('dst = (uint32_t)((int32_t)((int16_t)src) * (int32_t)((int16_t)0x%04x));' % imm)
            e('m_CarryVal = m_OverVal = (((int32_t)dst) >> 15 != 0) && (((int32_t)dst) >> 15 != -1);')
            e(self.reg_put(modrm, 1, 'dst')); return
        if 0x70 <= op < 0x80:
            d = s8(self.fetch()); tgt = (self.ip + d) & 0xffff
            cond = ['OF', '!OF', 'CF', '!CF', 'ZF', '!ZF', '(CF || ZF)', '!(CF || ZF)', 'SF', '!SF', 'PF', '!PF',
                    '((SF != OF) && (!ZF))', '((ZF) || (SF == OF))', '((ZF) || (SF != OF))', '((SF == OF) && (!ZF))'][op & 15]
            e('if (%s) m_ip = 0x%04x;' % (cond, tgt)); self.kind = 'jcc'; self.targets.append((self.ps, tgt)); return
        if op in (0x80, 0x81, 0x82, 0x83):
            modrm = self.fetch(); w = op & 1
            e('uint32_t dst = %s;' % self.rm_read(modrm, w))
            if op == 0x80: src = '0x%02x' % self.fetch()
            elif op == 0x81: src = '0x%04x' % self.fetchw()
            elif op == 0x82: src = '0x%02x' % (s8(self.fetch()) & 0xff)
            else: src = '0x%04x' % (s8(self.fetch()) & 0xffff)
            i = (modrm >> 3) & 7
            e('uint32_t src = %s;' % src); e(alu_body(i, w) + ';')
            if alu[i] != 'CMP': e(self.rm_put(modrm, w, 'dst'))
            return
        if op in (0x84, 0x85):
            modrm = self.fetch(); w = op & 1
            e('uint32_t src = %s; uint32_t dst = %s;' % (self.reg(modrm, w), self.rm_read(modrm, w))); e(('ANDW' if w else 'ANDB') + ';'); return
        if op in (0x86, 0x87):
            modrm = self.fetch(); w = op & 1
            e('uint32_t src = %s; uint32_t dst = %s;' % (self.reg(modrm, w), self.rm_read(modrm, w)))
            e(self.reg_put(modrm, w, 'dst')); e(self.rm_put(modrm, w, 'src')); return
        if op in (0x88, 0x89):
            modrm = self.fetch(); w = op & 1
            e('uint32_t src = %s;' % self.reg(modrm, w)); e(self.rm_write_only(modrm, w, 'src')); return
        if op in (0x8a, 0x8b):
            modrm = self.fetch(); w = op & 1
            e('uint32_t src = %s;' % self.rm_read(modrm, w)); e(self.reg_put(modrm, w, 'src')); return
        if op == 0x8c:
            modrm = self.fetch(); r = (modrm >> 3) & 7
            if r > 3: raise Untranslated('8c')
            e(self.rm_write_only(modrm, 1, 'm_s[%d]' % r)); return
        if op == 0x8d:
            modrm = self.fetch()
            if modrm >= 0xc0: raise Untranslated('lea reg')
            self.ea(modrm); e(self.reg_put(modrm, 1, 'eo')); return
        if op == 0x8e:
            modrm = self.fetch(); r = (modrm >> 3) & 7
            e('uint32_t src = %s;' % self.rm_read(modrm, 1))
            if r > 3: raise Untranslated('8e')
            e('m_s[%d] = (uint16_t)src;' % r)
            if r == 1: self.kind = 'ind'
            e('m_no_interrupt = 1;'); return
        if op == 0x8f:
            modrm = self.fetch()
            e('uint16_t tmp; POPV(tmp);'); e(self.rm_write_only(modrm, 1, 'tmp')); return
        if op == 0x90: return
        if 0x91 <= op <= 0x97: e('{ uint16_t t = m_w[%d]; m_w[%d] = m_w[AW]; m_w[AW] = t; }' % (op & 7, op & 7)); return
        if op == 0x98: e('SB(1, (GB(0) & 0x80) ? 0xff : 0);'); return
        if op == 0x99: e('m_w[DW] = (GB(1) & 0x80) ? 0xffff : 0;'); return
        if op == 0x9a:
            off = self.fetchw(); seg = self.fetchw()
            e('PUSH(m_s[PS]); PUSH(m_ip); m_ip = 0x%04x; m_s[PS] = 0x%04x;' % (off, seg))
            self.kind = 'call'; self.targets.append((seg, off)); return
        if op == 0x9c: e('{ uint16_t tmp = v33_psw(); PUSH(tmp); }'); return
        if op == 0x9d:
            e('{ uint32_t tmp; POPV(tmp); v33_set_psw((uint16_t)tmp); }')
            e('if (m_TF) v33_fallback(0xfffff);')     # (the trap after POPF: never in this game)
            return
        if op == 0x9e: e('{ uint32_t tmp = (v33_psw() & 0xff00) | (GB(1) & 0xd5); v33_set_psw((uint16_t)tmp); }'); return
        if op == 0x9f: e('SB(1, v33_psw() & 0xff);'); return
        if op in (0xa0, 0xa1, 0xa2, 0xa3):
            addr = self.fetchw(); b = self.def_base('DS0')
            if op == 0xa0: e('SB(0, rb(V33_WRAP(%s + 0x%04x)));' % (b, addr))
            elif op == 0xa1: e('m_w[AW] = rw(%s + 0x%04x);' % (b, addr))
            elif op == 0xa2: e('wb(V33_WRAP(%s + 0x%04x), GB(0));' % (b, addr))
            else: e('ww(%s + 0x%04x, m_w[AW]);' % (b, addr))
            return
        if op in (0xa8, 0xa9):
            if op == 0xa8: e('uint32_t src = 0x%02x; uint32_t dst = GB(0); ANDB;' % self.fetch())
            else: e('uint32_t src = 0x%04x; uint32_t dst = m_w[AW]; ANDW;' % self.fetchw())
            return
        if op in (0xa4, 0xa5, 0xa6, 0xa7, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf):
            e(self.string_op(op)); return
        if 0xb0 <= op < 0xb8: e('SB(%d, 0x%02x);' % ([0, 2, 4, 6, 1, 3, 5, 7][op & 7], self.fetch())); return
        if 0xb8 <= op < 0xc0: e('m_w[%d] = 0x%04x;' % (op & 7, self.fetchw())); return
        if op in (0xc0, 0xc1, 0xd0, 0xd1, 0xd2, 0xd3):
            self.shift(op); return
        if op == 0xc2:
            n = self.fetchw(); e('{ uint16_t t; POPV(t); m_ip = t; m_w[SP] += 0x%04x; }' % n); self.kind = 'ret'; return
        if op == 0xc3: e('{ uint16_t t; POPV(t); m_ip = t; }'); self.kind = 'ret'; return
        if op in (0xc4, 0xc5):
            modrm = self.fetch()
            if modrm >= 0xc0: raise Untranslated('les/lds reg')
            e('uint16_t tmp = %s;' % self.rm_read(modrm, 1)); e(self.reg_put(modrm, 1, 'tmp'))
            e('m_s[%s] = rw((ea & 0xf0000) | ((ea + 2) & 0xffff));' % ('DS1' if op == 0xc4 else 'DS0')); return
        if op in (0xc6, 0xc7):
            modrm = self.fetch(); w = op & 1
            if modrm >= 0xc0: e(self.rm_put(modrm, w, '0x%04x' % (self.fetchw() if w else self.fetch())))
            else:
                self.ea(modrm); v = self.fetchw() if w else self.fetch()
                e(self.rm_put(modrm, w, '0x%04x' % v))
            return
        if op == 0xc8:
            nb = self.fetchw(); level = self.fetch()
            e('PUSH(m_w[BP]); m_w[BP] = m_w[SP]; m_w[SP] -= 0x%04x;' % nb)
            for i in range(1, level): e('PUSH(rw(%s + ((uint16_t)(m_w[BP] - %d))));' % (self.def_base('SS'), i * 2))
            if level: e('PUSH(m_w[BP]);')
            return
        if op == 0xc9: e('m_w[SP] = m_w[BP]; { uint16_t t; POPV(t); m_w[BP] = t; }'); return
        if op in (0xca, 0xcb):
            n = self.fetchw() if op == 0xca else 0
            e('{ uint16_t t; POPV(t); m_ip = t; POPV(t); m_s[PS] = t; m_w[SP] += 0x%04x; }' % n); self.kind = 'ret'; return
        if op == 0xcf:
            e('{ uint16_t t; POPV(t); m_ip = t; POPV(t); m_s[PS] = t; } { uint32_t tmp; POPV(tmp); v33_set_psw((uint16_t)tmp); }')
            e('if (m_TF) v33_fallback(0xfffff);')
            self.kind = 'ret'; return
        if op == 0xd7: e('SB(0, rb(V33_WRAP(%s + ((m_w[BW] + GB(0)) & 0xffff))));' % self.def_base('DS0')); return
        if op in (0xe0, 0xe1, 0xe2, 0xe3):
            d = s8(self.fetch()); tgt = (self.ip + d) & 0xffff
            if op == 0xe3: e('if (m_w[CW] == 0) m_ip = 0x%04x;' % tgt)
            else:
                c = {0xe0: '!ZF && ', 0xe1: 'ZF && ', 0xe2: ''}[op]
                e('m_w[CW]--; if (%sm_w[CW]) m_ip = 0x%04x;' % (c, tgt))
            self.kind = 'jcc'; self.targets.append((self.ps, tgt)); return
        if op == 0xe4: e('SB(0, io_rb(0x%02x));' % self.fetch()); return
        if op == 0xe5: e('m_w[AW] = io_rw(0x%02x);' % self.fetch()); return
        if op == 0xe6: e('io_wb(0x%02x, GB(0));' % self.fetch()); return
        if op == 0xe7: e('io_ww(0x%02x, m_w[AW]);' % self.fetch()); return
        if op == 0xe8:
            d = s16(self.fetchw()); tgt = (self.ip + d) & 0xffff
            e('PUSH(m_ip); m_ip = 0x%04x;' % tgt); self.kind = 'call'; self.targets.append((self.ps, tgt)); return
        if op == 0xe9:
            d = s16(self.fetchw()); tgt = (self.ip + d) & 0xffff
            e('m_ip = 0x%04x;' % tgt); self.kind = 'jmp'; self.targets.append((self.ps, tgt)); return
        if op == 0xea:
            off = self.fetchw(); seg = self.fetchw()
            e('m_s[PS] = 0x%04x; m_ip = 0x%04x;' % (seg, off)); self.kind = 'jmp'; self.targets.append((seg, off)); return
        if op == 0xeb:
            d = s8(self.fetch()); tgt = (self.ip + d) & 0xffff
            e('m_ip = 0x%04x;' % tgt); self.kind = 'jmp'; self.targets.append((self.ps, tgt)); return
        if op == 0xec: e('SB(0, io_rb(m_w[DW]));'); return
        if op == 0xed: e('m_w[AW] = io_rw(m_w[DW]);'); return
        if op == 0xee: e('io_wb(m_w[DW], GB(0));'); return
        if op == 0xef: e('io_ww(m_w[DW], m_w[AW]);'); return
        if op in (0xf2, 0xf3):
            nxt = self.fetch()
            while nxt in (0x26, 0x2e, 0x36, 0x3e):
                self.prefix = {0x26: 0, 0x2e: 1, 0x36: 2, 0x3e: 3}[nxt]; nxt = self.fetch()
            if nxt not in (0xa4, 0xa5, 0xa6, 0xa7, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf): raise Untranslated('rep %02x' % nxt)
            stop = ''
            if nxt in (0xa6, 0xa7, 0xae, 0xaf): stop = ' && !ZF' if op == 0xf2 else ' && ZF'
            e('{ uint16_t c = m_w[CW]; if (c) do { %s c--; } while (c > 0%s); m_w[CW] = c; }' % (self.string_op(nxt), stop))
            return
        if op == 0xf5: e('m_CarryVal = !CF;'); return
        if op in (0xf6, 0xf7):
            self.grp3(op); return
        if op == 0xf8: e('m_CarryVal = 0;'); return
        if op == 0xf9: e('m_CarryVal = 1;'); return
        if op == 0xfa: e('m_IF = 0;'); return
        if op == 0xfb: e('m_IF = 1;'); return
        if op == 0xfc: e('m_DF = 0;'); return
        if op == 0xfd: e('m_DF = 1;'); return
        if op == 0xfe:
            modrm = self.fetch(); i = (modrm >> 3) & 7
            if i > 1: raise Untranslated('fe')
            e('uint32_t tmp = %s;' % self.rm_read(modrm, 0))
            inc = i == 0
            e('uint32_t tmp1 = tmp %s 1; m_OverVal = (tmp == 0x%s); SetAF(tmp1, tmp, 1); SetSZPF_Byte(tmp1);' % ('+' if inc else '-', '7f' if inc else '80'))
            e(self.rm_put(modrm, 0, 'tmp1')); return
        if op == 0xff:
            modrm = self.fetch(); i = (modrm >> 3) & 7
            e('uint32_t tmp = %s;' % self.rm_read(modrm, 1))
            if i in (0, 1):
                inc = i == 0
                e('uint32_t tmp1 = tmp %s 1; m_OverVal = (tmp == 0x%s); SetAF(tmp1, tmp, 1); SetSZPF_Word(tmp1);' % ('+' if inc else '-', '7fff' if inc else '8000'))
                e(self.rm_put(modrm, 1, 'tmp1')); return
            nextw = 'rw((ea & 0xf0000) | ((ea + 2) & 0xffff))'
            if i == 2: e('PUSH(m_ip); m_ip = (uint16_t)tmp;'); self.kind = 'ind'; return
            if i == 3:
                if modrm >= 0xc0: raise Untranslated('call far reg')
                e('uint16_t tmp1 = m_s[PS]; m_s[PS] = %s; PUSH(tmp1); PUSH(m_ip); m_ip = (uint16_t)tmp;' % nextw); self.kind = 'ind'; return
            if i == 4: e('m_ip = (uint16_t)tmp;'); self.kind = 'ind'; return
            if i == 5:
                if modrm >= 0xc0: raise Untranslated('jmp far reg')
                e('m_ip = (uint16_t)tmp; m_s[PS] = %s;' % nextw); self.kind = 'ind'; return
            if i == 6: e('PUSH(tmp);'); return
            raise Untranslated('ff /7')
        if op == 0x0f:
            raise Untranslated('0f %02x' % self.rom.m[self.lin()])
        raise Untranslated('%02x' % op)

    def string_op(self, op):
        ds0, ds1 = self.def_base('DS0'), '((uint32_t)m_s[DS1] << 4)'
        w = op & 1; st = ('(-4 * m_DF + 2)' if w else '(-2 * m_DF + 1)')
        if op in (0xa4, 0xa5):
            rd = 'rw(%s + m_w[IX])' % ds0 if w else 'rb(V33_WRAP(%s + m_w[IX]))' % ds0
            wr = 'ww(%s + m_w[IY], (uint16_t)tmp);' % ds1 if w else 'wb(V33_WRAP(%s + m_w[IY]), (uint8_t)tmp);' % ds1
            return '{ uint32_t tmp = %s; %s m_w[IY] += %s; m_w[IX] += %s; }' % (rd, wr, st, st)
        if op in (0xa6, 0xa7):
            s = 'rw(%s + m_w[IY])' % ds1 if w else 'rb(V33_WRAP(%s + m_w[IY]))' % ds1
            d = 'rw(%s + m_w[IX])' % ds0 if w else 'rb(V33_WRAP(%s + m_w[IX]))' % ds0
            return '{ uint32_t src = %s; uint32_t dst = %s; %s; m_w[IY] += %s; m_w[IX] += %s; }' % (s, d, 'SUBW' if w else 'SUBB', st, st)
        if op in (0xaa, 0xab):
            return ('{ ww(%s + m_w[IY], m_w[AW]); m_w[IY] += %s; }' % (ds1, st)) if w else ('{ wb(V33_WRAP(%s + m_w[IY]), GB(0)); m_w[IY] += %s; }' % (ds1, st))
        if op in (0xac, 0xad):
            return ('{ m_w[AW] = rw(%s + m_w[IX]); m_w[IX] += %s; }' % (ds0, st)) if w else ('{ SB(0, rb(V33_WRAP(%s + m_w[IX]))); m_w[IX] += %s; }' % (ds0, st))
        if op in (0xae, 0xaf):
            s = 'rw(%s + m_w[IY])' % ds1 if w else 'rb(V33_WRAP(%s + m_w[IY]))' % ds1
            return '{ uint32_t src = %s; uint32_t dst = %s; %s; m_w[IY] += %s; }' % (s, 'm_w[AW]' if w else 'GB(0)', 'SUBW' if w else 'SUBB', st)
        raise Untranslated('string %02x' % op)

    def shift(self, op):
        e = self.emit
        w = op & 1; modrm = self.fetch(); i = (modrm >> 3) & 7
        e('uint32_t src = %s; uint32_t dst = src; (void)src;' % self.rm_read(modrm, w))
        B = 'WORD' if w else 'BYTE'; SZ = 'Word' if w else 'Byte'; msk = '0x8000' if w else '0x80'
        put = self.rm_put(modrm, w, 'dst')
        if op in (0xd0, 0xd1):        # by 1: MAME sets the overflow after
            if i == 6: raise Untranslated('shla')
            if i < 4: e('%s_%s; %s m_OverVal = (src ^ dst) & %s;' % (['ROL', 'ROR', 'ROLC', 'RORC'][i], B, put, msk))
            elif i == 4: e('dst <<= 1; SetCF%s(dst); SetSZPF_%s(dst); %s m_OverVal = (src ^ dst) & %s;' % ('W' if w else 'B', SZ, put, msk))
            elif i == 5: e('dst >>= 0; m_CarryVal = dst & 0x1; dst >>= 1; SetSZPF_%s(dst); %s m_OverVal = (src ^ dst) & %s;' % (SZ, put, msk))
            else: e('dst = ((%s)dst) >> 0; m_CarryVal = dst & 0x1; dst = ((%s)((%s)dst)) >> 1; SetSZPF_%s(dst); %s m_OverVal = 0;'
                    % ('int16_t' if w else 'int8_t', 'int16_t' if w else 'int8_t', 'uint16_t' if w else 'uint8_t', SZ, put))
            return
        c = ('0x%02x' % self.fetch()) if op in (0xc0, 0xc1) else 'GB(2)'
        e('uint8_t c = %s;' % c)
        if i == 6: raise Untranslated('shla')
        if i < 4: e('if (c) { do { %s_%s; c--; } while (c > 0); %s }' % (['ROL', 'ROR', 'ROLC', 'RORC'][i], B, put))
        elif i == 4: e('if (c) { dst <<= c; SetCF%s(dst); SetSZPF_%s(dst); %s }' % ('W' if w else 'B', SZ, put))
        elif i == 5: e('if (c) { dst >>= c - 1; m_CarryVal = dst & 0x1; dst >>= 1; SetSZPF_%s(dst); %s }' % (SZ, put))
        else:
            t = 'int16_t' if w else 'int8_t'; u = 'uint16_t' if w else 'uint8_t'
            e('if (c) { dst = (uint32_t)(((%s)dst) >> (c - 1)); m_CarryVal = dst & 0x1; dst = (uint32_t)(((%s)((%s)dst)) >> 1); SetSZPF_%s(dst); %s }' % (t, t, u, SZ, put))

    def grp3(self, op):
        e = self.emit
        w = op & 1; modrm = self.fetch(); i = (modrm >> 3) & 7
        e('uint32_t tmp = %s;' % self.rm_read(modrm, w))
        if i == 0:
            v = self.fetchw() if w else self.fetch()
            e('tmp &= 0x%04x; m_CarryVal = m_OverVal = 0; SetSZPF_%s(tmp);' % (v, 'Word' if w else 'Byte')); return
        if i == 2: e(self.rm_put(modrm, w, '~tmp')); return
        if i == 3:
            e('m_CarryVal = (tmp != 0); tmp = (~tmp) + 1; SetSZPF_%s(tmp);' % ('Word' if w else 'Byte'))
            e(self.rm_put(modrm, w, 'tmp & %s' % ('0xffff' if w else '0xff'))); return
        if i == 4:
            if w: e('uint32_t r = (uint32_t)m_w[AW] * tmp; m_w[AW] = r & 0xffff; m_w[DW] = (uint16_t)(r >> 16); m_CarryVal = m_OverVal = (m_w[DW] != 0);')
            else: e('uint32_t r = GB(0) * tmp; m_w[AW] = (uint16_t)r; m_CarryVal = m_OverVal = (GB(1) != 0);')
            return
        if i == 5:
            if w: e('int32_t r = (int32_t)((int16_t)m_w[AW]) * (int32_t)((int16_t)tmp); m_w[AW] = r & 0xffff; m_w[DW] = (uint16_t)(r >> 16); m_CarryVal = m_OverVal = (m_w[DW] != 0);')
            else: e('int32_t r = (int16_t)((int8_t)GB(0)) * (int16_t)((int8_t)tmp); m_w[AW] = (uint16_t)r; m_CarryVal = m_OverVal = (GB(1) != 0);')
            return
        if i == 6:      # DIVU: a divide by zero / an overflow goes to MAME's core (the interrupt): never in this game
            if w: e('if (tmp) { uint32_t u = (((uint32_t)m_w[DW]) << 16) | m_w[AW]; uint32_t u2 = u % tmp; if ((u /= tmp) > 0xffff) v33_fallback(0xffffe); else { m_w[AW] = (uint16_t)u; m_w[DW] = (uint16_t)u2; } } else v33_fallback(0xffffe);')
            else: e('if (tmp) { uint32_t u = m_w[AW]; uint32_t u2 = u % tmp; if ((u /= tmp) > 0xff) v33_fallback(0xffffe); else { SB(0, (uint8_t)u); SB(1, (uint8_t)u2); } } else v33_fallback(0xffffe);')
            return
        if i == 7:
            if w: e('if (tmp) { int32_t r = (int32_t)(((uint32_t)m_w[DW] << 16) + m_w[AW]); int32_t r2 = r % (int32_t)((int16_t)tmp); if ((r /= (int32_t)((int16_t)tmp)) > 0xffff) v33_fallback(0xffffe); else { m_w[AW] = (uint16_t)r; m_w[DW] = (uint16_t)r2; } } else v33_fallback(0xffffe);')
            else: e('if (tmp) { int32_t r = (int16_t)m_w[AW]; int32_t r2 = r % (int16_t)((int8_t)tmp); if ((r /= (int16_t)((int8_t)tmp)) > 0xff) v33_fallback(0xffffe); else { SB(0, (uint8_t)r); SB(1, (uint8_t)r2); } } else v33_fallback(0xffffe);')
            return
        raise Untranslated('f6/f7 /1')

def keep16(body):
    """a register's value stays below 0x10000 (v33state.h keeps them in 32 bits): += -= -- written out with a cast"""
    body = re.sub(r'(m_[ws]\[[A-Za-z0-9]+\]) ([-+])= ([^;]+);', r'\1 = (uint16_t)(\1 \2 (\3));', body)
    body = re.sub(r'(m_[ws]\[[A-Za-z0-9]+\])--;', r'\1 = (uint16_t)(\1 - 1);', body)
    body = re.sub(r'(m_[ws]\[[A-Za-z0-9]+\])\+\+;', r'\1 = (uint16_t)(\1 + 1);', body)
    return body

def translate(rom, ps, ip):
    d = Dec(rom, ps, ip)
    try:
        d.decode()
        body = keep16(' '.join(d.code))
        if SSCONST[0] is not None:
            body = re.sub(r'(m_s\[(?:SS|2)\] = [^;]+;)', r'\1 V33_SS_SET();', body)
    except Untranslated as u:
        d.kind = 'fallback'; body = None; d.why = str(u)
    return d, body

def main():
    a = sys.argv[1:]
    rom = Rom(a[0]); out = a[1]; pre = a[2]; blocks = '--blocks' in a
    global IDLE
    IDLE = set()
    if '--native' in a: NATIVE.update(l.split()[-1].lstrip('_') for l in open(a[a.index('--native') + 1]) if l.strip())   # functions written by hand (nat/, docs/11)
    if '--local' in a: LOCALF.update(l.split()[-1].lstrip('_') for l in open(a[a.index('--local') + 1]) if l.strip())   # functions whose registers live in the function (docs/11)
    FUNCS_ONLY[0] = '--funcs-only' in a   # the Saturn's build: the functions alone (no single instructions, no blocks)
    RET_ALL[0] = '--ret-all' in a
    RET_UNSEEN[0] = '--ret-unseen' in a
    # --open <file>: subroutines ('ps:ip' a line) that code outside the translation calls too (ghost.cpp's CALLEES): every
    # flag live at their returns, and listed in v33_open[] - the fallback steps such a call alone and the translation
    # runs the subroutine (docs/29)
    OPEN.clear()
    if '--open' in a: OPEN.update(tuple(int(v, 16) for v in l.split()[0].split(':')) for l in open(a[a.index('--open') + 1]) if l.strip())
    EXIT_DEAD_OLD[0] = '--exit-dead-old' in a
    EXIT_DEAD[0] = '--exit-dead' in a or EXIT_DEAD_OLD[0]     # a subroutine entered only by returns: every flag live after its return     # every flag live after a return (docs/03-04's rule)
    NO_INLINE[0] = '--inline' not in a  # (--inline: small subroutines copied into their callers; docs/08: 1.5 % for +230 KB, off)
    NO_IRET_ENTRY[0] = '--no-iret-entries' in a
    IRQ_ALL[0] = '--irq-all' in a     # interrupts at every block with no live flag (docs/03-04's rule)
    if '--ss' in a: SSCONST[0] = int(a[a.index('--ss') + 1], 16)   # the stack segment never written by the program: a constant
    if '--idle' in a: IDLE = set(tuple(int(v, 16) for v in x.split(':')) for x in a[a.index('--idle') + 1].split(','))   # the game's wait loops: V33_IDLE() there (IP set: which)
    pcs = []
    for l in open(pre + '.pcs'):
        l = l.strip()
        if not l: continue
        ps, ip = l.split(':'); pcs.append((int(ps, 16), int(ip, 16)))
    o = open(out, 'w')
    o.write('/* generated by tools/v33/xlat.py from R-Type Leo\'s program ROM: do not commit (game data) */\n')
    if SSCONST[0] is not None: o.write('#define V33_SS_CONST 0x%04x\n' % SSCONST[0])
    o.write('#include "rt.h"\n\n')
    names = []; nfb = 0; why = {}
    for ps, ip in pcs:
        d, body = translate(rom, ps, ip)
        lin = ((ps << 4) + ip) & 0xfffff
        nm = 'I_%05x_%04x' % (lin, ps)
        if body is None: nfb += 1; why[d.why] = why.get(d.why, 0) + 1
        if FUNCS_ONLY[0]: names.append((ps, ip, nm)); continue
        if body is None: o.write('static void %s(void) { v33_fallback(0x%05x); }\n' % (nm, lin))
        else: o.write('static void %s(void) { m_ip = 0x%04x; { %s } }\n' % (nm, d.ip, body))
        names.append((ps, ip, nm))
    if not FUNCS_ONLY[0]:
        o.write('\nconst struct v33_ins { uint16_t ps, ip; void (*f)(void); } v33_ins[] = {\n')
        for ps, ip, nm in names: o.write('  {0x%04x, 0x%04x, %s},\n' % (ps, ip, nm))
        o.write('};\nconst int v33_n_ins = %d;\n' % len(names))
    if blocks: write_blocks(o, rom, pcs, pre)
    o.close()
    if SSCONST[0] is not None:      # the stack segment's base as a constant (rt.h V33_SSB)
        t = open(out).read()
        for d in [translate(rom, ps, ip)[1] for ps, ip in pcs]:
            if d is not None and re.search(r'm_s\[(SS|2)\]\s*=(?!=)|POPV\(m_s\[(SS|2)\]\)', d) and 'V33_SS_SET' not in d:
                sys.exit('xlat: --ss, but the program writes SS: ' + d)
        open(out, 'w').write(t.replace('((uint32_t)m_s[SS] << 4)', 'V33_SSB'))
    print('xlat: %d instructions, %d to MAME\'s core' % (len(names), nfb), sorted(why.items(), key=lambda x: -x[1])[:12])

# ---- what each instruction reads and writes of the state (from its C, with rt.h's macros expanded by gcc -E)
import re, subprocess, os, tempfile
VARS = ['w0', 'w1', 'w2', 'w3', 'w4', 'w5', 'w6', 'w7', 's0', 's1', 's2', 's3', 'ip',
        'C', 'O', 'A', 'S', 'Z', 'P', 'TF', 'IF', 'DF', 'MF', 'NI']
FLAGS = ['C', 'O', 'A', 'S', 'Z', 'P']
RET_UNSEEN = [False]
OPEN = set()
EXIT_DEAD = [False]
EXIT_DEAD_OLD = [False]; GHOST_MAX = 24
LIVE_OUT = [None]
UNK_ONLY = set()
SSCONST = [None]
IRQ_ALL = [False]
NO_IRET_ENTRY = [False]   # (--no-iret-entries, docs/37: where MAME's interrupts returned to starts no block)
RET_ALL = [False]
KILL = [None]
NO_INLINE = [True]; INLINE_BLOCKS = 12; INLINE_INS = 48
FUNCS_ONLY = [False]
LOCALF = set()
NATIVE = set()
_U = ['#undef m_w', '#undef m_s', '#undef LDW', '#undef LDS', '#undef STW', '#undef STS']
LOC_ON = ['#ifdef V33_HYBRID'] + _U + ['#define m_w lw', '#define m_s ls', '#define LDW(i) (lw[i] = G->w[i])',
          '#define LDS(i) (ls[i] = G->s[i])', '#define STW(i) (G->w[i] = lw[i])', '#define STS(i) (G->s[i] = ls[i])', '#endif']
LOC_OFF = ['#ifdef V33_HYBRID'] + _U + ['#define m_w (G->w)', '#define m_s (G->s)', '#define LDW(i) do { } while (0)',
           '#define LDS(i) do { } while (0)', '#define STW(i) do { } while (0)', '#define STS(i) do { } while (0)', '#endif']
CNAME = {'C': r'v33\.CarryVal', 'O': r'v33\.OverVal', 'A': r'v33\.AuxVal', 'S': r'v33\.SignVal', 'Z': r'v33\.ZeroVal', 'P': r'v33\.ParityVal',
         'TF': r'v33\.TF', 'IF': r'v33\.IF', 'DF': r'v33\.DF', 'MF': r'v33\.MF', 'NI': r'v33\.no_int', 'ip': r'v33\.ip'}   # (rt.h's names, expanded)
def expand(bodies):
    here = os.path.dirname(os.path.abspath(__file__))
    with tempfile.NamedTemporaryFile('w', suffix='.c', delete=False) as f:
        f.write('#include "rt.h"\n')
        for i, b in enumerate(bodies): f.write('@@%d@@ %s\n' % (i, b))
        name = f.name
    # (expanded with the registers in the local copy, so each function's register uses are seen: V33_HYBRID's
    # functions get LDW / STW too, which are nothing there; --local functions use them, docs/11)
    out = subprocess.run(['gcc', '-E', '-P', '-DV33_LOCALREGS', '-I', here, name], capture_output=True, text=True).stdout
    os.unlink(name)
    res = {}
    for l in out.split('\n'):
        m = re.match(r'^@@(\d+)@@ (.*)$', l)
        if m: res[int(m.group(1))] = m.group(2)
    return res
def rw_sets(text):
    """(reads, writes, full writes) of the state in an instruction's expanded C"""
    toks = []
    for m in re.finditer(r'\bv33\.w\[([^\]]*)\]', text):
        try: k = eval(m.group(1), {}, {'AW': 0, 'CW': 1, 'DW': 2, 'BW': 3, 'SP': 4, 'BP': 5, 'IX': 6, 'IY': 7})
        except Exception: k = None
        toks.append(('w%d' % k if isinstance(k, int) else 'wall', m.end()))
    for m in re.finditer(r'\bv33\.s\[([^\]]*)\]', text):
        e = m.group(1).replace('DS1', '0').replace('PS', '1').replace('SS', '2').replace('DS0', '3')
        try: k = eval(e, {}, {})
        except Exception: k = None
        toks.append(('s%d' % k if isinstance(k, int) else 'sall', m.end()))
    for v, c in CNAME.items():
        for m in re.finditer(r'\b%s\b' % c, text): toks.append((v, m.end()))
    rd, wr = set(), set()
    for v, end in toks:
        rest = text[end:end + 3]
        vs = [v] if v not in ('wall', 'sall') else (['w%d' % i for i in range(8)] if v == 'wall' else ['s%d' % i for i in range(4)])
        if re.match(r'\s*=(?!=)', rest):
            wr.update(vs)
            if v in ('wall', 'sall'): rd.update(vs)     # (an index not known here: not a full write)
        elif re.match(r'\s*(\+\+|--|[-+|&^]=|<<=|>>=)', rest): wr.update(vs); rd.update(vs)
        else: rd.update(vs)
    return rd, wr

def write_blocks(o, rom, pcs, pre):
    dec = {}
    for ps, ip in pcs: dec[(ps, ip)] = translate(rom, ps, ip)
    entry = set()
    for l in open(pre + '.flow'):
        a, b = l.split()
        ps, ip = (int(x, 16) for x in b.split(':'))
        if a in ('irq', 'start'): entry.add((ps, ip)); continue
        aps, aip = (int(x, 16) for x in a.split(':'))
        d = dec.get((aps, aip))
        # (--no-iret-entries, the Saturn's build - docs/37: an interrupt's return. MAME took its interrupts at any
        # instruction, and the traces' 1,285 such places - the more the hotter the code - each started a block: a
        # compare cut off from its jump, a label, an entry of the resume table. The Saturn takes an interrupt only at
        # an interrupt point or in the wait loop, which are block starts without this; the PC host, which gives each
        # interrupt at MAME's very instruction, keeps them)
        if NO_IRET_ENTRY[0] and d is not None and d[0].kind == 'ret' and getattr(d[0], 'op', None) == 0xcf: continue
        if d is None or d[0].kind != 'seq' or d[0].ip != ip or aps != ps: entry.add((ps, ip))
    for (ps, ip), (d, body) in dec.items():
        for t in d.targets:
            if t in dec: entry.add(t)
        if d.kind in ('jcc', 'call') and (ps, d.ip) in dec: entry.add((ps, d.ip))
    # each instruction's reads and writes
    keys = sorted(dec); idx = {k: i for i, k in enumerate(keys)}
    ex = expand([('@IPZ@ { %s }' % dec[k][1]) if dec[k][1] is not None else 'v33_fallback(0);' for k in keys])
    use = {}
    for k in keys:
        if dec[k][1] is None: use[k] = (set(VARS), set(VARS)); continue
        rd, wr = rw_sets(ex[idx[k]].replace('@IPZ@', '', 1)); use[k] = (rd, wr)
    # the blocks
    blocks = {}
    for (ps, ip) in sorted(entry):
        cur = (ps, ip); seq = []
        while True:
            d, body = dec[cur]; seq.append(cur)
            nxt = (cur[0], d.ip)
            if d.kind != 'seq' or body is None or nxt not in dec or nxt in entry or len(seq) >= 64: break
            cur = nxt
        last = dec[seq[-1]][0]
        succ = []; known = True
        if last.kind in ('seq', 'jcc'): succ.append((seq[-1][0], last.ip))
        if last.kind in ('jcc', 'jmp', 'call'): succ += last.targets
        if last.kind in ('ret', 'ind', 'fallback') or dec[seq[-1]][1] is None: known = False
        succ = [x for x in succ]
        if any(x not in entry for x in succ):
            if known: UNK_ONLY.add((ps, ip))      # (only a way out to code the traces never ran)
            known = False
        blocks[(ps, ip)] = (seq, succ, known)
    # flag liveness over the blocks (an exit to code not in the list, a return or an indirect jump: all live)
    gen, kill = {}, {}
    for b, (seq, succ, known) in blocks.items():
        g, kl = set(), set()
        for k in seq:
            rd, wr = use[k]
            g |= (rd & set(FLAGS)) - kl
            kl |= (wr - rd) & set(FLAGS)
        gen[b], kill[b] = g, kl
    KILL[0] = kill
    # a return: the flags live where it can go - where the traces saw it go, and after every call to a subroutine
    # whose region holds it (a subroutine entered other than by a call, or a place not in the list: all live)
    FI[0] = fi = func_info(dec, blocks, pre)
    rt = {}
    if not RET_ALL[0]:
        obs = {}
        for a, b2 in fi['flow']:
            if a in ('irq', 'start'): continue
            ka = fi['key'](a); d = dec.get(ka)
            if d is not None and d[0].kind == 'ret': obs.setdefault(ka, set()).add(fi['key'](b2))
        callers = {}            # a subroutine -> the places its calls return to (None: unknown)
        for b, (seq, succ, known) in blocks.items():
            last = dec[seq[-1]][0]; fall = (seq[-1][0], last.ip)
            if last.kind == 'call': tg = [t for t in last.targets]
            elif getattr(last, 'indcall', False): tg = sorted(fi['ind_t'].get(seq[-1], ()))
            else: continue
            for t in tg: callers.setdefault(t, set()).update([fall] + fi['alt_ret'](fall))
            if os.environ.get('XLAT_DBG2') and '%04x:%04x' % seq[-1] == os.environ['XLAT_DBG2']: print('xlat dbg2: block', b, 'last', seq[-1], last.kind, tg, fall, file=sys.stderr)
        for a, b2 in fi['flow']:
            if a in ('irq', 'start'): callers.setdefault(fi['key'](b2), set()).add(None)
        for k in OPEN:
            if k in fi['fentry']: callers.setdefault(k, set()).add(None)
        # a subroutine jumped to (a tail call, or an indirect jump that is not a call) returns where its jumper does
        jumped = {}
        for f, r in fi['regions'].items():
            for b in r:
                seq = blocks[b][0]; last = dec[seq[-1]][0]
                tg = list(last.targets) if last.kind in ('jcc', 'jmp') else (sorted(fi['ind_t'].get(seq[-1], ())) if last.kind == 'ind' and not getattr(last, 'indcall', False) else [])
                for t in tg:
                    if t in fi['fentry'] and t != f: jumped.setdefault(t, set()).add(f)
        # a subroutine no call or jump reaches, entered only by returns (a return address pushed, then a jump): it
        # returns where the traces saw it go (its places are its returns' observed ones)
        by_ret = set()
        for a, b2 in fi['flow']:
            if a in ('irq', 'start'): continue
            d = dec.get(fi['key'](a))
            if d is not None and d[0].kind == 'ret': by_ret.add(fi['key'](b2))
        jumped_to = set()
        for f, r in fi['regions'].items():
            for b in r:
                last = dec[blocks[b][0][-1]][0]
                jumped_to.update(last.targets if last.kind in ('jcc', 'jmp') else ())
                if last.kind == 'ind' and not getattr(last, 'indcall', False): jumped_to.update(fi['ind_t'].get(blocks[b][0][-1], ()))
        ret_to = {f: set(callers.get(f, set() if (f in by_ret and f not in jumped_to and not RET_UNSEEN[0]) else {None})) for f in fi['fentry']}
        for f in fi['pseudo']: ret_to[f] = set() if (f in by_ret and f not in jumped_to and not RET_UNSEEN[0]) else {None}
        ch = True
        while ch:
            ch = False
            for t, js in jumped.items():
                for g in js:
                    if not ret_to[g] <= ret_to[t]: ret_to[t] |= ret_to[g]; ch = True
        holders = {}
        for f, r in fi['regions'].items():
            for b in r: holders.setdefault(b, set()).add(f)
        for b, (seq, succ, known) in blocks.items():
            if dec[seq[-1]][0].kind != 'ret' or dec[seq[-1]][1] is None: continue
            places = set(obs.get(seq[-1], ()))
            for f in holders.get(b, ()): places |= ret_to[f]
            if os.environ.get('XLAT_DBG') and '%04x:%04x' % seq[-1] == os.environ['XLAT_DBG']: print('xlat dbg: ret', seq[-1], 'holders', holders.get(b), 'places', places, file=sys.stderr)
            if not holders.get(b) or None in places or any(p not in blocks for p in places): continue
            rt[b] = sorted(places)
    fi['rt'] = rt
    # --exit-dead with a fallback (docs/31). The code the traces never ran is run by MAME's core (the game build's
    # fallback), on the flags the V33's state holds: the flags that code reads before it writes them are live on the
    # way out to it. So it is decoded here - not translated - from each such way out, GHOST_MAX instructions at most
    # (past that, at a return, an indirect jump or what cannot be decoded: every flag live), and takes part in the
    # liveness as blocks of one instruction. --exit-dead-old: the rule as it was (no flag live on such a way out).
    ghost = {}; glive = {}
    if EXIT_DEAD[0] and not EXIT_DEAD_OLD[0]:
        starts = sorted(set(x for b in UNK_ONLY for x in blocks[b][1] if x not in blocks))
        for gs in starts:
            todo = [gs]; n = 0
            while todo:
                a = todo.pop()
                if a in blocks or a in ghost: continue
                if n >= GHOST_MAX: ghost[a] = None; continue
                n += 1
                d, body = dec[a] if a in dec else translate(rom, a[0], a[1])
                if body is None or d.kind in ('ret', 'ind', 'irq', 'fallback'): ghost[a] = None; continue
                nx = []
                if d.kind in ('seq', 'jcc', 'call'): nx.append((a[0], d.ip))
                if d.kind in ('jcc', 'jmp', 'call'): nx += list(d.targets)
                ghost[a] = [body, nx]
                todo += nx
        gk = [a for a in sorted(ghost) if ghost[a] is not None]
        gx = expand(['@IPZ@ { %s }' % ghost[a][0] for a in gk])
        for i, a in enumerate(gk):
            rd, wr = rw_sets(gx[i].replace('@IPZ@', '', 1))
            ghost[a] = (rd & set(FLAGS), (wr - rd) & set(FLAGS), ghost[a][1])
        glive = {a: set(FLAGS) for a in ghost}
        print('xlat: --exit-dead: %d ways out to code the traces never ran, %d instructions of it read for their flags' % (len(starts), len(gk)), file=sys.stderr)
    def liveness(exit_dead):
        live_in = {b: set(FLAGS) for b in blocks}
        for a in glive: glive[a] = set(FLAGS)
        changed = True
        while changed:
            changed = False
            for b, (seq, succ, known) in blocks.items():
                out = live_out_of(b, seq, succ, known, live_in, exit_dead)
                li = gen[b] | (out - kill[b])
                if li != live_in[b]: live_in[b] = li; changed = True
            if exit_dead:
                for a, g in ghost.items():
                    if g is None: continue
                    out = set().union(*[live_in[x] if x in blocks else glive.get(x, set(FLAGS)) for x in g[2]])
                    li = g[0] | (out - g[1])
                    if li != glive[a]: glive[a] = li; changed = True
        return live_in
    def live_out_of(b, seq, succ, known, live_in, exit_dead):
        if exit_dead and b in UNK_ONLY: out = set().union(*[live_in[x] if x in blocks else (set() if EXIT_DEAD_OLD[0] else glive.get(x, set(FLAGS))) for x in succ])
        elif exit_dead and dec[seq[-1]][0].kind == 'ind' and fi['ind_t'].get(seq[-1]):
            out = set().union(*[live_in[x] for x in fi['ind_t'][seq[-1]] if x in blocks])   # (where the traces saw it go)
        else: out = set(FLAGS) if not known else set().union(*[live_in[x] for x in succ]) if succ else set(FLAGS)
        if b in rt: out = set().union(*[live_in[x] for x in rt[b]])
        return out
    # (--exit-dead: no flag live on a way out to code the traces never ran - a build with no interpreter for such
    # code; the interrupt points are still chosen by the full rule, so they stay where the checker's build has them)
    live_in = liveness(False)
    live_irq = live_in
    # where an interrupt may be taken (also no flag live there): a subroutine's start (a call's target, an interrupt's,
    # the start), a loop's head (a jump back to it), with --irq-all every block. The functions and the blocks take
    # them at the same places, so the two are checked against each other.
    heads = set(b for b in blocks if IRQ_ALL[0])
    for a in open(pre + '.flow'):
        x, y = a.split()
        if x in ('irq', 'start'): heads.add(tuple(int(v, 16) for v in y.split(':')))
    for b, (seq, succ, known) in blocks.items():
        last = dec[seq[-1]][0]
        if last.kind == 'call' or last.kind == 'ind': heads.update(t for t in last.targets if t in blocks)
        if last.kind in ('jcc', 'jmp'):
            for t in last.targets:
                if t in blocks and t[0] == seq[-1][0] and t[1] <= seq[-1][1]: heads.add(t)
    if not IRQ_ALL[0]:      # (an indirect call's targets: from the traces)
        for a in open(pre + '.flow'):
            x, y = a.split()
            if x in ('irq', 'start'): continue
            k = tuple(int(v, 16) for v in x.split(':')); d = dec.get(k)
            if d is not None and d[0].kind == 'ind': heads.add(tuple(int(v, 16) for v in y.split(':')))
    irqpt = set(b for b in blocks if b in heads and not (live_in[b] & set(FLAGS)))
    if EXIT_DEAD[0]: live_in = liveness(True)
    if ghost:
        st_ = sorted(set(x for b in UNK_ONLY for x in blocks[b][1] if x not in blocks))
        print('xlat: --exit-dead: flags live on %d of those ways out; the first instruction there reads a flag on %d'
              % (sum(1 for x in st_ if glive.get(x, set(FLAGS))), sum(1 for x in st_ if ghost.get(x) is not None and ghost[x][0])), file=sys.stderr)
        if os.environ.get('XLAT_GHOST'):
            with open(os.environ['XLAT_GHOST'], 'w') as gf:
                for x in st_: gf.write('%04x:%04x %s %s\n' % (x[0], x[1], ''.join(sorted(glive.get(x, set(FLAGS)))) or '-', 'reads ' + ''.join(sorted(ghost[x][0])) if ghost.get(x) is not None and ghost[x][0] else ''))
    LIVE_OUT[0] = {b: live_out_of(b, *blocks[b], live_in, EXIT_DEAD[0]) for b in blocks}   # (shgen.py)
    nb = ninsn = 0; o.write('\n/* the blocks */\n'); names = []; safe = 0
    for b, (seq, succ, known) in sorted(blocks.items()):
        ps, ip = b
        out = set(FLAGS) if not known else (set().union(*[live_in[x] for x in succ]) if succ else set(FLAGS))
        # what to load (read before written in the block) and to store (written; flags only if live after)
        need, written, full = set(), set(), set()
        for k in seq:
            rd, wr = use[k]
            need |= rd - full
            full |= wr - rd
            written |= wr
        need.add('ip'); written.add('ip')
        store = set(v for v in written if v not in FLAGS or v in out)
        parts = []
        for k in seq:
            d, body = dec[k]
            lin = ((k[0] << 4) + k[1]) & 0xfffff
            if body is None: parts.append('m_ip = 0x%04x; BLOCK_STORE_ALL; v33_fallback(0x%05x); BLOCK_LOAD_ALL;' % (k[1], lin))
            else: parts.append('m_ip = 0x%04x; { %s }' % (d.ip, body if k == seq[-1] else body.replace('m_no_interrupt = 1;', '')))   # (no_int: the next instruction uses it up)
        order = [v for v in VARS]
        lin = ((ps << 4) + ip) & 0xfffff
        nm = 'B_%05x_%04x' % (lin, ps)
        if not FUNCS_ONLY[0]:
            o.write('static void %s(void) { BLOCK_DECL; %s\n  %s\n  %s }\n' % (nm, ' '.join(ld(v) for v in order if v in need),
                    '\n  '.join(parts), ' '.join(st(v) for v in order if v in store)))
        ok = b in irqpt
        safe += ok
        lm = sum({'C': 0x1, 'P': 0x4, 'A': 0x10, 'Z': 0x40, 'S': 0x80, 'O': 0x800}[f] for f in live_in[b] & set(FLAGS))
        names.append((ps, ip, len(seq), nm, ok, lm)); nb += 1; ninsn += len(seq)
    if FUNCS_ONLY[0]:       # (the Saturn's build: every block is in a function, the dispatcher needs no block table)
        o.write('\nconst struct v33_blk { uint16_t ps, ip, n, irq_ok, live; void (*f)(void); } v33_blk[1];\nconst int v33_n_blk = 0;\n')
    else:
        o.write('\nconst struct v33_blk { uint16_t ps, ip, n, irq_ok, live; void (*f)(void); } v33_blk[] = {\n')
        for ps, ip, n, nm, ok, lm in names: o.write('  {0x%04x, 0x%04x, %d, %d, 0x%04x, %s},\n' % (ps, ip, n, int(ok), lm, nm))
        o.write('};\nconst int v33_n_blk = %d;\n' % len(names))
    print('xlat: %d blocks, %d instructions in them (%.1f a block), %d with no flag live at the start (interrupts there)' % (nb, ninsn, ninsn / max(nb, 1), safe))
    write_funcs(o, dec, blocks, entry, live_in, pre, use, irqpt)

FIELD = {'C': 'CarryVal', 'O': 'OverVal', 'A': 'AuxVal', 'S': 'SignVal', 'Z': 'ZeroVal', 'P': 'ParityVal',
         'TF': 'TF', 'IF': 'IF', 'DF': 'DF', 'MF': 'MF', 'NI': 'no_int', 'ip': 'ip'}
def ld(v):        # (rt.h LDW / LDS / STW / STS: nothing where the registers stay in the global struct, V33_HYBRID)
    if v[0] == 'w': return 'LDW(%s);' % v[1]
    if v[0] == 's': return 'LDS(%s);' % v[1]
    if v in ('TF', 'IF', 'DF', 'MF', 'NI'): return 'LDX(%s);' % FIELD[v]
    return 'v33.%s = G->%s;' % (FIELD[v], FIELD[v])
def st(v):
    if v[0] == 'w': return 'STW(%s);' % v[1]
    if v[0] == 's': return 'STS(%s);' % v[1]
    if v in ('TF', 'IF', 'DF', 'MF', 'NI'): return 'STX(%s);' % FIELD[v]
    return 'G->%s = v33.%s;' % (FIELD[v], FIELD[v])

def func_info(dec, blocks, pre):
    """the subroutines: their starts, their regions of blocks, the indirect jumps' targets, where returns went"""
    flow = []
    for l in open(pre + '.flow'):
        a, b = l.split(); flow.append((a, b))
    def key(t): return tuple(int(x, 16) for x in t.split(':'))
    fentry = set(); ind_t = {}
    for a, b in flow:
        bk = key(b)
        if a in ('irq', 'start'): fentry.add(bk); continue
        ak = key(a); d = dec.get(ak)
        if d is None: continue
        d = d[0]
        if d.kind == 'ind': ind_t.setdefault(ak, set()).add(bk)
    for k, (d, body) in dec.items():
        if d.kind == 'call':
            for t in d.targets:
                if t in blocks: fentry.add(t)
    # indirect calls: the ff /2, /3 instructions (decoded again for the ModRM field)
    for k, (d, body) in dec.items():
        if d.kind == 'ind' and d.op == 0xff:
            m = d.rom.m[(((k[0] << 4) + k[1]) & 0xfffff) + (1 if d.prefix is None else 2)]
            if (m >> 3) & 7 in (2, 3):
                for t in ind_t.get(k, ()):
                    if t in blocks: fentry.add(t)
                d.indcall = True
    fentry = set(f for f in fentry if f in blocks)
    # where returns went (a callee that reads data after its call returns past it: the call's other return places)
    ret_t = set()
    for a, b in flow:
        if a in ('irq', 'start'): continue
        d = dec.get(key(a))
        if d is not None and d[0].kind == 'ret': ret_t.add(key(b))
    def alt_ret(fall):
        return sorted(t for t in ret_t if t[0] == fall[0] and fall[1] < t[1] <= fall[1] + 16 and t in blocks)
    def region_of(f):
        # the region: the blocks reached from f without a call and without entering another subroutine's start
        region = []; seen = {f}; todo = [f]
        while todo:
            b = todo.pop(); region.append(b)
            seq, succ, known = blocks[b]
            last = dec[seq[-1]][0]
            nxt = []
            if last.kind in ('seq', 'jcc', 'call') or getattr(last, 'indcall', False): nxt.append((seq[-1][0], last.ip))
            if last.kind == 'call' or getattr(last, 'indcall', False): nxt += alt_ret((seq[-1][0], last.ip))
            if last.kind in ('jcc', 'jmp'): nxt += last.targets
            if last.kind == 'ind' and not getattr(last, 'indcall', False): nxt += sorted(ind_t.get(seq[-1], ()))
            for t in nxt:
                if t in blocks and t not in seen and (t not in fentry or t == f):
                    seen.add(t); todo.append(t)
        return region
    # blocks no subroutine reaches (code entered by a return to a place no call left from, by an indirect jump
    # outside any subroutine, or the main loop): a region of their own from the first such block, so the dispatcher
    # runs them as C functions too (entered only by the dispatcher; never a boundary for the others)
    regions = {f: region_of(f) for f in fentry}
    covered = set(b for r in regions.values() for b in r)
    pseudo = []
    for b in sorted(blocks):
        if b in covered: continue
        r = region_of(b); regions[b] = r; covered |= set(r); pseudo.append(b)
    return dict(fentry=fentry, ind_t=ind_t, ret_t=ret_t, alt_ret=alt_ret, regions=regions, pseudo=pseudo, key=key, flow=flow)

FI = [None]
ANALYSIS = [None]

def write_funcs(o, dec, blocks, entry, live_in, pre, use, irqpt):
    """each V33 subroutine as one C function F_<linear>_<ps>(): its blocks as labels, jumps inside it as gotos, a call as
    a C call (the V33 stack still gets the return address; on return the popped address is checked), a return as a C
    return. A jump to another subroutine's start is a tail call. An interrupt is taken (rt.h V33_IRQ_POINT) at a block
    with no live flag. Anything unexpected (a return to another place, an indirect jump to code not in the function)
    sets v33_unwind and returns; every caller then returns too, up to v33_run(), which goes on from the state's PS:IP."""
    fi = FI[0]
    fentry, ind_t, alt_ret, regions, pseudo = fi['fentry'], fi['ind_t'], fi['alt_ret'], fi['regions'], fi['pseudo']
    ANALYSIS[0] = dict(dec=dec, blocks=blocks, entry=entry, live_in=live_in, live_out=LIVE_OUT[0], use=use, irqpt=irqpt, fi=fi, idle=IDLE)   # (shgen.py, docs/12)
    def nm_f(k): return 'F_%05x_%04x' % (((k[0] << 4) + k[1]) & 0xfffff, k[0])
    def lab(k): return 'L_%05x_%04x' % (((k[0] << 4) + k[1]) & 0xfffff, k[0])
    o.write('\n/* the subroutines */\n')
    for f in sorted(fentry): o.write('static void %s(void);\n' % nm_f(f))    # (the pseudo-regions: below)
    # small subroutines that call nothing and leave only by their return: copied into their callers (--inline)
    leaf = set()
    if not NO_INLINE[0]:
        for g in fentry:
            r = regions[g]; rs = set(r); ok = len(r) <= INLINE_BLOCKS and g not in IDLE
            n_ins = 0
            for b in r:
                seq = blocks[b][0]; last = dec[seq[-1]][0]; lk = seq[-1]; n_ins += len(seq)
                if b in IDLE or any(dec[k][1] is None for k in seq): ok = False; break
                if last.kind in ('call', 'ind'): ok = False; break
                nx = []
                if last.kind in ('seq', 'jcc'): nx.append((lk[0], last.ip))
                if last.kind in ('jcc', 'jmp'): nx += last.targets
                if last.kind not in ('seq', 'jcc', 'jmp', 'ret') or any(t not in rs for t in nx): ok = False; break
            if ok and n_ins <= INLINE_INS: leaf.add(g)
    print('xlat: %d small subroutines copied into their callers' % len(leaf))
    nf = 0; nblk = 0; res = {}
    for f in sorted(fentry) + pseudo:
        region = regions[f]
        inreg = set(region)
        def go(t):          # a jump to t
            if t in inreg: return 'goto %s;' % lab(t)
            if t in fentry: return 'V33_TAIL(%s);' % nm_f(t)
            return 'V33_EXIT();'
        # the state it loads and stores: what its instructions touch (a field it only reads is never stored; a field
        # it does not touch stays in the global struct, right for its callees and callers) - not with V33_FULLCOPY
        touched, written = {'ip', 'NI', 'IF', 's1'}, {'ip', 'NI'}
        inl = set()             # the small subroutines this one calls directly (copied in)
        for b in region:
            seq = blocks[b][0]; last = dec[seq[-1]][0]
            if last.kind == 'call' and last.targets[0] in leaf and dec[seq[-1]][1] is not None: inl.add(last.targets[0])
        for b in list(region) + [cb for g in inl for cb in regions[g]]:
            for k in blocks[b][0]:
                rd, wr = use[k]; touched |= rd | wr; written |= wr
        order = [v for v in VARS if v in touched]
        def call_t(fn, fall, callee, nb):
            # a call: a flag stored only if the callee may read it or it is live at the return (the flags' liveness:
            # live_in), loaded again only if live at the return; a flag left out is dead wherever the call can lead
            fl_live = set(live_in.get(fall, FLAGS)) if fall in blocks else set(FLAGS)
            need = fl_live | (set(live_in[callee]) if callee in blocks else set(FLAGS))
            sts = ' '.join(st(v) for v in order if v in written and (v not in FLAGS or v in need))
            lds = ' '.join(ld(v) for v in order if v not in FLAGS or v in fl_live)
            alt = [t for t in alt_ret(fall) if t in inreg]
            if alt:     # (the other return places: a goto there)
                lds += ' if (m_s[PS] != 0x%04x || m_ip != 0x%04x) switch (((uint32_t)m_s[PS] << 16) | m_ip) { %s default: V33_EXIT_NF(); }' % (
                    fall[0], fall[1], ' '.join('case 0x%08xu: goto %s;' % ((t[0] << 16) | t[1], lab(t)) for t in alt))
            return 'V33_CALL_T(%s, 0x%04x, 0x%04x, %d, %s, %s);' % (fn + '();' if re.match(r'^\w+$', fn) else fn, fall[0], fall[1], nb, sts or '(void)0;', lds or '(void)0;')
        out_pre = ['#if !defined(V33_FULLCOPY) && !defined(V33_GLOBAL)', '#undef BLOCK_LOAD', '#undef BLOCK_STORE',
                   '#define BLOCK_LOAD do { %s } while (0)' % ' '.join(ld(v) for v in order),
                   '#define BLOCK_STORE do { %s } while (0)' % ' '.join(st(v) for v in order if v in written),
                   '#undef BLOCK_STORE_IRQ',     # (at an interrupt point no flag is live: the flags are not stored)
                   '#define BLOCK_STORE_IRQ do { %s } while (0)' % ' '.join(st(v) for v in order if v in written and v not in FLAGS), '#endif']
        # entered at any of its blocks when v33_resume is set (rt_run.c: the dispatcher going on inside a subroutine
        # whose C caller is gone - after an unwind, or the code a top-level call returned to)
        cases = ' '.join('case 0x%08xu: goto %s;' % ((b[0] << 16) | b[1], lab(b)) for b in sorted(region))
        # the flags its normal entry must load: read before written, or stored somewhere (a call, a return, an exit)
        # on a path where nothing wrote them first (a value it was never given would be stored); the resume path
        # loads everything (docs/08)
        kill = KILL[0]; allw = set(v for v in written if v in FLAGS)
        succ_r, stores, reload = {}, {}, {}
        for b in region:
            seq = blocks[b][0]; last = dec[seq[-1]][0]; lk = seq[-1]; fall = (lk[0], last.ip)
            sc, stx, rl = [], set(), set()
            def g2(t):
                if t in inreg: sc.append(t)
                else: stx.update(allw)
            if dec[lk][1] is None: stx.update(allw)
            elif last.kind == 'seq': g2(fall)
            elif last.kind == 'jcc': g2(last.targets[0]); g2(fall)
            elif last.kind == 'jmp':
                if last.targets[0][0] != lk[0]: stx.update(allw)
                g2(last.targets[0])
            elif last.kind == 'call' or (last.kind == 'ind' and getattr(last, 'indcall', False)):
                t = last.targets[0] if last.kind == 'call' else None
                callee = t if (t is not None and t in fentry) else None
                fl_live = set(live_in.get(fall, FLAGS)) if fall in blocks else set(FLAGS)
                need = fl_live | (set(live_in[callee]) if callee in blocks else set(FLAGS))
                stx.update(allw & need); rl = fl_live
                g2(fall)
                for t2 in alt_ret(fall):
                    if t2 in inreg: sc.append(t2)
            elif last.kind == 'ind':
                for t2 in ind_t.get(lk, ()):
                    if t2 in inreg: sc.append(t2)
                stx.update(allw)
            elif last.kind == 'ret':
                if b in FI[0]['rt']: stx.update(allw & set().union(*[live_in[x] for x in FI[0]['rt'][b]]))
                else: stx.update(allw)
            else: stx.update(allw)
            succ_r[b], stores[b], reload[b] = sc, stx, rl
        ALLF = set(FLAGS)
        md_in = {b: (set() if b == f else set(ALLF)) for b in region}
        ch = True
        while ch:
            ch = False
            for b in region:
                o_ = md_in[b] | kill[b] | reload[b]
                for t in succ_r[b]:
                    if t != f and not md_in[t] <= o_:
                        n_ = md_in[t] & o_
                        if n_ != md_in[t]: md_in[t] = n_; ch = True
        needl = set(live_in.get(f, ALLF)) & ALLF
        for b in region:
            needl |= stores[b] - (md_in[b] | kill[b])
            if b in IDLE: needl |= allw - md_in[b]
        if inl: needl |= allw
        ent = ' '.join(ld(v) for v in order if v == 'ip' or (v in FLAGS and v in needl) or v not in FLAGS)
        if nm_f(f) in LOCALF:     # (its registers in its local copy, loaded and stored at its edges: rt.h V33_LOC_ON)
            out_pre = out_pre + LOC_ON
        nat = nm_f(f) in NATIVE     # (written by hand in nat/<name>.c: the translation stays as <name>_x, docs/11)
        out = out_pre + ['static void %s%s(void) { BLOCK_DECL;' % (nm_f(f), '_x' if nat else ''),
               '  if (__builtin_expect(v33_resume, 0)) { BLOCK_LOAD; v33_resume = 0; switch (((uint32_t)m_s[PS] << 16) | m_ip) { %s default: V33_EXIT(); } }' % cases,
               '  %s goto %s;' % (ent, lab(f))]
        for b in region: res.setdefault(b, f)
        sites = []
        for b in sorted(region):
            seq, succ, known = blocks[b]
            ok = b in irqpt
            out.append('%s:%s%s V33_COUNT(%d);' % (lab(b), (' m_ip = 0x%04x; V33_IDLE();' % b[1]) if b in IDLE else '', (' V33_IRQ_POINT(0x%04x, 0x%04x);' % b) if ok else '', len(seq)))
            for k in seq:
                d, body = dec[k]
                lin = ((k[0] << 4) + k[1]) & 0xfffff
                if body is None: out.append('  m_ip = 0x%04x; BLOCK_STORE; v33_fallback(0x%05x); BLOCK_LOAD;' % (k[1], lin))
                else:
                    if k != seq[-1]: body = body.replace('m_no_interrupt = 1;', '')   # (the next instruction uses it up)
                    out.append('  m_ip = 0x%04x; { %s }' % (d.ip, body))
            last = dec[seq[-1]][0]; lk = seq[-1]
            fall = (lk[0], last.ip)
            if dec[lk][1] is None: out.append('  V33_EXIT();')
            elif last.kind == 'seq': out.append('  ' + go(fall))
            elif last.kind == 'jcc':
                t = last.targets[0]
                out.append('  if (m_ip == 0x%04x) { %s } else { %s }' % (t[1], go(t), go(fall)))
            elif last.kind == 'jmp':
                t = last.targets[0]
                if t[0] != lk[0]: out.append('  if (m_s[PS] != 0x%04x) V33_EXIT(); %s' % (t[0], go(t)))
                else: out.append('  ' + go(t))
            elif last.kind == 'call' and last.targets[0] in inl:
                n_site = len(sites); sites.append((last.targets[0], fall))
                out.append('  if (m_s[PS] != 0x%04x) V33_EXIT(); goto I%d_%s;' % (last.targets[0][0], n_site, lab(last.targets[0])))
            elif last.kind == 'call':
                t = last.targets[0]
                callee = nm_f(t) if t in fentry else None
                out.append('  %s %s' % (call_t(callee or 'v33_call_any', fall, t if callee else None, 2 * dec[lk][1].count('PUSH(')), go(fall)))
            elif last.kind == 'ind' and getattr(last, 'indcall', False):
                # (the targets the traces saw: a switch, the rest through the lookup)
                ts = [t for t in sorted(ind_t.get(lk, ())) if t in fentry]
                fn = ('switch (((uint32_t)m_s[PS] << 16) | m_ip) { %s default: v33_call_any(); }' % ' '.join(
                    'case 0x%08xu: %s(); break;' % ((t[0] << 16) | t[1], nm_f(t)) for t in ts)) if ts else 'v33_call_any'
                out.append('  %s %s' % (call_t(fn, fall, None, 2 * dec[lk][1].count('PUSH(')), go(fall)))
            elif last.kind == 'ind':
                ts = [t for t in sorted(ind_t.get(lk, ())) if t in inreg]
                cases = ' '.join('case 0x%08x: goto %s;' % ((t[0] << 16) | t[1], lab(t)) for t in ts)
                out.append('  switch (((uint32_t)m_s[PS] << 16) | m_ip) { %s default: V33_EXIT(); }' % cases)
            elif last.kind == 'ret':
                if b in FI[0]['rt']:      # (the flags live where it can return to)
                    fl = set().union(*[live_in[x] for x in FI[0]['rt'][b]])
                    out.append('  RET_STORE(%s); return;' % (' '.join(st(v) for v in order if v in written and (v not in FLAGS or v in fl)) or '(void)0;'))
                else: out.append('  BLOCK_STORE; return;')
            else: out.append('  V33_EXIT();')
        for n_site, (g, fall) in enumerate(sites):
            for cb in sorted(regions[g]):
                seq = blocks[cb][0]
                out.append('I%d_%s:%s V33_COUNT(%d);' % (n_site, lab(cb), (' V33_IRQ_POINT(0x%04x, 0x%04x);' % cb) if cb in irqpt else '', len(seq)))
                for k in seq:
                    d, body = dec[k]
                    if k != seq[-1]: body = body.replace('m_no_interrupt = 1;', '')
                    out.append('  m_ip = 0x%04x; { %s }' % (d.ip, body))
                last = dec[seq[-1]][0]; lk = seq[-1]; nx = (lk[0], last.ip)
                if last.kind == 'seq': out.append('  goto I%d_%s;' % (n_site, lab(nx)))
                elif last.kind == 'jcc':
                    t = last.targets[0]
                    out.append('  if (m_ip == 0x%04x) goto I%d_%s; else goto I%d_%s;' % (t[1], n_site, lab(t), n_site, lab(nx)))
                elif last.kind == 'jmp':
                    t = last.targets[0]
                    if t[0] != lk[0]: out.append('  if (m_s[PS] != 0x%04x) V33_EXIT();' % t[0])
                    out.append('  goto I%d_%s;' % (n_site, lab(t)))
                else:       # the return: back to the call's next instruction (or a place it is known to return to)
                    alts = [t for t in alt_ret(fall) if t in inreg]
                    out.append('  if (m_s[PS] == 0x%04x && m_ip == 0x%04x) { %s }%s V33_EXIT();' % (fall[0], fall[1], go(fall),
                               ''.join(' if (m_s[PS] == 0x%04x && m_ip == 0x%04x) goto %s;' % (t[0], t[1], lab(t)) for t in alts)))
        out.append('}')
        if nat: out += ['#include "nat/%s.c"' % nm_f(f)]
        if nm_f(f) in LOCALF:     # its registers in local arrays (gcc keeps them in registers: constant indices only)
            out[len(out_pre)] = out[len(out_pre)].replace('{ BLOCK_DECL;', '{ BLOCK_DECL; uint32_t lw[8], ls[4];', 1)
            out += LOC_OFF

        o.write('\n'.join(out) + '\n')
        nf += 1; nblk += len(region)
    o.write('#if !defined(V33_FULLCOPY) && !defined(V33_GLOBAL)\n#undef BLOCK_LOAD\n#undef BLOCK_STORE\n#undef BLOCK_STORE_IRQ\n#define BLOCK_LOAD do { v33 = *G; } while (0)\n#define BLOCK_STORE do { *G = v33; } while (0)\n#define BLOCK_STORE_IRQ BLOCK_STORE\n#endif\n')
    o.write('\nconst struct v33_fn { uint16_t ps, ip; void (*f)(void); } v33_fn[] = {\n')
    for f in sorted(fentry): o.write('  {0x%04x, 0x%04x, %s},\n' % (f[0], f[1], nm_f(f)))
    o.write('};\nconst int v33_n_fn = %d;\n' % len(fentry))
    op = sorted((f[0] << 16 | f[1]) for f in fentry if f in OPEN)
    o.write('\n/* the subroutines code outside the translation may call (--open): sorted keys ps << 16 | ip */\n')
    o.write('const uint32_t v33_open[] = { %s };\nconst int v33_n_open = %d;\n' % (', '.join('0x%08x' % k for k in op) or '0', len(op)))
    print('xlat: %d open subroutines (of %d listed)' % (len(op), len(OPEN)))
    print('xlat: %d regions of blocks no subroutine reaches' % len(pseudo))
    o.write('\n/* each block inside a subroutine: the subroutine to resume it in */\n')
    o.write('const struct v33_fn v33_res[] = {\n')
    for b in sorted(res): o.write('  {0x%04x, 0x%04x, %s},\n' % (b[0], b[1], nm_f(res[b])))
    o.write('};\nconst int v33_n_res = %d;\n' % len(res))
    print('xlat: %d subroutines, %d blocks in them (a block can be in more than one)' % (nf, nblk))

if __name__ == '__main__':
    main()
