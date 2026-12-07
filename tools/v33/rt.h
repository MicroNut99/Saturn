/* rt.h - the state the translated V33 code works on (R-Type Leo Saturn, docs/03).
   The flags are kept as MAME's nec core keeps them (src/devices/cpu/nec/necmacro.h, necpriv.ipp; BSD-3-Clause,
   copyright-holders: Bryan McPhail): a value per flag, the flag read from it when needed, so every flag - the
   undefined ones too - comes out as MAME's. Plain C, for gcc on the PC and sh-elf gcc on the Saturn: no aliasing of
   the byte registers (the SH-2 is big-endian). */
#ifndef V33_RT_H
#define V33_RT_H
#include <stdint.h>

/* the registers stay in the global struct and the rest (IP, the flags) in a function's local copy: the default
   (docs/04: the cheapest on the SH-2). V33_LOCALREGS: everything in the copy; V33_GLOBAL: nothing. */
#if !defined(V33_LOCALREGS) && !defined(V33_GLOBAL) && !defined(V33_HYBRID)
#define V33_HYBRID
#endif
enum { AW = 0, CW, DW, BW, SP, BP, IX, IY };
enum { DS1 = 0, PS, SS, DS0 };

#include "v33state.h"
extern struct v33_state v33;
#define m_w v33.w
#define m_s v33.s
#define m_ip v33.ip
#define m_SignVal v33.SignVal
#define m_AuxVal v33.AuxVal
#define m_OverVal v33.OverVal
#define m_ZeroVal v33.ZeroVal
#define m_CarryVal v33.CarryVal
#define m_ParityVal v33.ParityVal
#define m_TF v33.TF
#define m_IF v33.IF
#define m_DF v33.DF
#define m_MF v33.MF
#define m_no_interrupt v33.no_int
extern const uint8_t v33_parity[256];

/* the stack segment's base: a constant where the program never writes SS (xlat.py --ss) */
#ifdef V33_SS_CONST
#define V33_SSB ((uint32_t)V33_SS_CONST << 4)
void v33_ss_bad(void);                         /* the boot set SS to another value: the constant is wrong */
#define V33_SS_SET() do { if (m_s[SS] != V33_SS_CONST) v33_ss_bad(); } while (0)
#else
#define V33_SSB ((uint32_t)m_s[SS] << 4)
#endif

/* the bus (the PC checker's or the Saturn's) */
#ifdef V33_SAT
/* the Saturn's: the V33's 1 MB in one block, each 16-bit word with its two bytes swapped (the byte at V33 address a is
   at a ^ 1), so an even word is one big-endian load. A write below VRAM (the ROM) or to page F (sprite RAM, palette and
   the sprite and video control registers) goes to a function. */
extern uint8_t v33_mem[0x100000];             /* (an array at a fixed address: the linker's; not the state, so gcc knows a
                                                  write to it leaves the state alone) */
void v33_wb_slow(uint32_t a, uint8_t d);
#ifdef V33_EPAGE
/* a window of the V33's RAM (V33_HWLO, V33_HWSIZE bytes; page E by default: the work RAM, where SS points) in an array
   of its own in RAM-H; the rest of the 1 MB in the cart (docs/06, 09). An SS-relative address is 0xE0000 + a 16-bit
   offset (V33_SSB a constant), so gcc drops the test for those. */
#ifndef V33_HWLO
#define V33_HWLO 0xe0000u
#endif
#ifndef V33_HWSIZE
#define V33_HWSIZE 0x10000u
#endif
extern uint8_t v33_e[V33_HWSIZE];
#define V33_INE(a) ((uint32_t)(a) - V33_HWLO < V33_HWSIZE)
#define V33_E(a) (v33_e + ((uint32_t)(a) - V33_HWLO))
static inline __attribute__((always_inline)) uint8_t rb(uint32_t a) {
	return V33_INE(a) ? v33_e[(a - V33_HWLO) ^ 1] : v33_mem[a ^ 1];
}
#ifdef V33_VGEN
extern volatile uint32_t gm_vgen[256], gm_pgen;   /* (the M92's VRAM, its palette written: docs/27, 28) */
extern volatile uint8_t gm_vblk[2048];            /* (docs/42: and a count for each 32 bytes - 8 entries of a row - raised BEFORE the row's) */
#define V33_VBUMP(a) do { if ((uint32_t)(a) - 0xd0000 < 0x10000) { gm_vblk[((uint32_t)(a) - 0xd0000) >> 5]++; gm_vgen[((uint32_t)(a) - 0xd0000) >> 8]++; } \
                          else if ((uint32_t)(a) - 0xf8800 < 0x800) gm_pgen++; } while (0)
#else
#define V33_VBUMP(a) do { } while (0)
#endif
static inline __attribute__((always_inline)) void wb(uint32_t a, uint8_t d) {
	if (V33_INE(a)) v33_e[(a - V33_HWLO) ^ 1] = d;
	else if (__builtin_expect(a - 0xc0000 < 0x3fff0, 1)) { v33_mem[a ^ 1] = d; V33_VBUMP(a); } else v33_wb_slow(a, d);
}
#define V33_WRAP(a) (a)
static inline __attribute__((always_inline)) uint16_t rw(uint32_t a) {
	if (__builtin_expect(!(a & 1), 1)) return V33_INE(a) ? *(const uint16_t *)V33_E(a) : *(const uint16_t *)(v33_mem + a);
	return (uint16_t)(rb(a) | (rb(a + 1) << 8));
}
static inline __attribute__((always_inline)) void ww(uint32_t a, uint16_t d) {
	if (__builtin_expect(!(a & 1), 1)) {
		if (V33_INE(a)) { *(uint16_t *)V33_E(a) = d; return; }
		if (a - 0xc0000 < 0x3ffee) { *(uint16_t *)(v33_mem + a) = d; V33_VBUMP(a); return; }
	}
	wb(a, (uint8_t)d); wb(a + 1, (uint8_t)(d >> 8));
}
#else
static inline __attribute__((always_inline)) uint8_t rb(uint32_t a) { return v33_mem[a ^ 1]; }
/* (0xC0000-0xFFFEF is plain memory to the game's bus as the checker has it - VRAM, the work RAM, page F's sprite RAM,
   palette and registers: the picture reads them from here at the end of a frame; below is ROM, above the reset code) */
#ifdef V33_WCHECK
static inline __attribute__((always_inline)) void wb(uint32_t a, uint8_t d) {
	if (__builtin_expect(a - 0xc0000 < 0x3fff0, 1)) v33_mem[a ^ 1] = d; else v33_wb_slow(a, d);
}
#define V33_WOK(a) ((a) - 0xc0000 < 0x3ffee)
#else
/* (no test: the game writes only its RAM - none of the 12 windows writes outside 0xC0000-0xFFFEF, docs/11; the PC
   checker's bus still ignores such a write, so a translation that made one would show there) */
static inline __attribute__((always_inline)) void wb(uint32_t a, uint8_t d) { v33_mem[a ^ 1] = d; }
#define V33_WOK(a) 1
#endif
/* an address is a segment's base + a 16-bit offset, so below 0x110000: the block has the first 64 KB again after its
   1 MB (the ROM: never written), and an address needs no wrapping to 1 MB to be read. A write past 1 MB goes to
   v33_wb_slow(), which wraps it. */
#define V33_WRAP(a) (a)
static inline __attribute__((always_inline)) uint16_t rw(uint32_t a) {
	if (__builtin_expect(!(a & 1), 1)) return *(const uint16_t *)(v33_mem + a);
	return (uint16_t)(v33_mem[a - 1] | (v33_mem[(a + 1) ^ 1] << 8));
}
static inline __attribute__((always_inline)) void ww(uint32_t a, uint16_t d) {
	if (__builtin_expect(!(a & 1) && V33_WOK(a), 1)) { *(uint16_t *)(v33_mem + a) = d; return; }
	wb(a, (uint8_t)d); wb(a + 1, (uint8_t)(d >> 8));
}
#endif
#else
#define V33_WRAP(a) ((a) & 0xfffff)
uint8_t rb(uint32_t a);
void wb(uint32_t a, uint8_t d);
#ifdef V33_STATS                               /* (the PC checker: how often a word is odd, a write outside the RAM) */
extern unsigned long v33_st_rw, v33_st_rw_odd, v33_st_ww, v33_st_ww_odd, v33_st_rw_odd_e;
#define V33_ST(x) (x++)
#else
#define V33_ST(x) ((void)0)
#endif
static inline uint16_t rw(uint32_t a) { V33_ST(v33_st_rw); if (a & 1) { V33_ST(v33_st_rw_odd); if ((a & 0xf0000) == 0xe0000) V33_ST(v33_st_rw_odd_e); } return (uint16_t)(rb(a & 0xfffff) | (rb((a + 1) & 0xfffff) << 8)); }
static inline void ww(uint32_t a, uint16_t d) { V33_ST(v33_st_ww); if (a & 1) V33_ST(v33_st_ww_odd); wb(a & 0xfffff, (uint8_t)d); wb((a + 1) & 0xfffff, (uint8_t)(d >> 8)); }
#endif
uint16_t io_rw(uint32_t p);
uint8_t io_rb(uint32_t p);
void io_ww(uint32_t p, uint16_t d);
void io_wb(uint32_t p, uint8_t d);
void v33_fallback(uint32_t linear);  /* an instruction the translator does not do: MAME's core runs it */


/* the byte registers: AL AH CL CH DL DH BL BH = 0..7 (macros: a block's local copies of the state are used) */
#if defined(V33_SAT) && defined(V33_HYBRID) && !defined(V33_SB_MASK)
/* (the SH-2 is big-endian and the registers are 32-bit fields in the global struct, the high half zero: a byte
   register is the field's byte 3 or 2, read and written alone - docs/11) */
#define GB(i) (((const uint8_t *)&m_w[(i) >> 1])[3 - ((i) & 1)])
#define SB(i, v) do { ((uint8_t *)&m_w[(i) >> 1])[3 - ((i) & 1)] = (uint8_t)(v); } while (0)
#else
#define GB(i) (((i) & 1) ? (uint8_t)(m_w[(i) >> 1] >> 8) : (uint8_t)m_w[(i) >> 1])
#define SB(i, v) do { uint8_t sb_v_ = (uint8_t)(v); if ((i) & 1) m_w[(i) >> 1] = (uint16_t)((m_w[(i) >> 1] & 0x00ff) | (sb_v_ << 8)); else m_w[(i) >> 1] = (uint16_t)((m_w[(i) >> 1] & 0xff00) | sb_v_); } while (0)
#endif

#define CF (m_CarryVal != 0)
#define SF (m_SignVal < 0)
#define ZF (m_ZeroVal == 0)
#define PF v33_parity[(uint8_t)m_ParityVal]
#define AF (m_AuxVal != 0)
#define OF (m_OverVal != 0)

#define SetCFB(x) (m_CarryVal = (x) & 0x100)
#define SetCFW(x) (m_CarryVal = (x) & 0x10000)
#define SetAF(x, y, z) (m_AuxVal = ((x) ^ ((y) ^ (z))) & 0x10)
#define SetSZPF_Byte(x) (m_SignVal = m_ZeroVal = m_ParityVal = (int8_t)(x))
#define SetSZPF_Word(x) (m_SignVal = m_ZeroVal = m_ParityVal = (int16_t)(x))
#define SetOFW_Add(x, y, z) (m_OverVal = ((x) ^ (y)) & ((x) ^ (z)) & 0x8000)
#define SetOFB_Add(x, y, z) (m_OverVal = ((x) ^ (y)) & ((x) ^ (z)) & 0x80)
#define SetOFW_Sub(x, y, z) (m_OverVal = ((z) ^ (y)) & ((z) ^ (x)) & 0x8000)
#define SetOFB_Sub(x, y, z) (m_OverVal = ((z) ^ (y)) & ((z) ^ (x)) & 0x80)

#define ADDB { uint32_t res = dst + src; SetCFB(res); SetOFB_Add(res, src, dst); SetAF(res, src, dst); SetSZPF_Byte(res); dst = (uint8_t)res; }
#define ADDW { uint32_t res = dst + src; SetCFW(res); SetOFW_Add(res, src, dst); SetAF(res, src, dst); SetSZPF_Word(res); dst = (uint16_t)res; }
#define SUBB { uint32_t res = dst - src; SetCFB(res); SetOFB_Sub(res, src, dst); SetAF(res, src, dst); SetSZPF_Byte(res); dst = (uint8_t)res; }
#define SUBW { uint32_t res = dst - src; SetCFW(res); SetOFW_Sub(res, src, dst); SetAF(res, src, dst); SetSZPF_Word(res); dst = (uint16_t)res; }
#define ORB  { dst |= src; m_CarryVal = m_OverVal = m_AuxVal = 0; SetSZPF_Byte(dst); }
#define ORW  { dst |= src; m_CarryVal = m_OverVal = m_AuxVal = 0; SetSZPF_Word(dst); }
#define ANDB { dst &= src; m_CarryVal = m_OverVal = m_AuxVal = 0; SetSZPF_Byte(dst); }
#define ANDW { dst &= src; m_CarryVal = m_OverVal = m_AuxVal = 0; SetSZPF_Word(dst); }
#define XORB { dst ^= src; m_CarryVal = m_OverVal = m_AuxVal = 0; SetSZPF_Byte(dst); }
#define XORW { dst ^= src; m_CarryVal = m_OverVal = m_AuxVal = 0; SetSZPF_Word(dst); }

#define ROL_BYTE m_CarryVal = dst & 0x80; dst = (dst << 1) + CF
#define ROL_WORD m_CarryVal = dst & 0x8000; dst = (dst << 1) + CF
#define ROR_BYTE m_CarryVal = dst & 0x1; dst = (dst >> 1) + (CF << 7)
#define ROR_WORD m_CarryVal = dst & 0x1; dst = (dst >> 1) + (CF << 15)
#define ROLC_BYTE dst = (dst << 1) + CF; SetCFB(dst)
#define ROLC_WORD dst = (dst << 1) + CF; SetCFW(dst)
#define RORC_BYTE dst = (CF << 8) + dst; m_CarryVal = dst & 0x01; dst >>= 1
#define RORC_WORD dst = (CF << 16) + dst; m_CarryVal = dst & 0x01; dst >>= 1

#define v33_psw() ((uint16_t)((int)CF | 0x02 | ((int)PF << 2) | ((int)AF << 4) | ((int)ZF << 6) | ((int)SF << 7) | (m_TF << 8) | (m_IF << 9) \
                  | (m_DF << 10) | ((int)OF << 11) | 0x7000 | (m_MF << 15)))
#define v33_set_psw(fv) do { uint16_t f_ = (uint16_t)(fv); \
	m_CarryVal = f_ & 0x0001; m_ParityVal = !(f_ & 0x0004); m_AuxVal = f_ & 0x0010; m_ZeroVal = !(f_ & 0x0040); \
	m_SignVal = (f_ & 0x0080) ? -1 : 0; m_TF = (f_ & 0x0100) == 0x0100; m_IF = (f_ & 0x0200) == 0x0200; \
	m_DF = (f_ & 0x0400) == 0x0400; m_OverVal = f_ & 0x0800; m_MF = 1; } while (0)   /* (MAME: MD || m_em; m_em stays 1 on the V33) */

/* a block works on a local copy of the state, named v33 too (it shadows the global): a write through a byte pointer
   cannot touch it, so the compiler keeps what the block uses in registers. G reaches the global from inside. */
static struct v33_state *const G = &v33;
#ifdef V33_GLOBAL                              /* (a variant: the code works on the global state itself) */
#define BLOCK_DECL (void)0
#define BLOCK_LOAD do { } while (0)
#define BLOCK_STORE do { } while (0)
#else
#define BLOCK_DECL struct v33_state v33
#define BLOCK_LOAD do { v33 = *G; } while (0)
#define BLOCK_STORE do { *G = v33; } while (0)
#endif
#define BLOCK_ENTER BLOCK_DECL; BLOCK_LOAD
#ifdef V33_HYBRID                              /* (a variant: the registers stay in the global struct, the rest in the copy) */
#undef m_w
#undef m_s
#define m_w (G->w)
#define m_s (G->s)
#define LDW(i) do { } while (0)
#define LDS(i) do { } while (0)
#define STW(i) do { } while (0)
#define STS(i) do { } while (0)
/* (the mode flags and the interrupt hold stay in the global struct too: rarely written, read at interrupt points) */
#undef m_TF
#undef m_IF
#undef m_DF
#undef m_MF
#undef m_no_interrupt
#define m_TF (G->TF)
#define m_IF (G->IF)
#define m_DF (G->DF)
#define m_MF (G->MF)
#define m_no_interrupt (G->no_int)
#define LDX(f) do { } while (0)
#define STX(f) do { } while (0)
#else
#define LDX(f) (v33.f = G->f)
#define STX(f) (G->f = v33.f)
#define LDW(i) (v33.w[i] = G->w[i])
#define LDS(i) (v33.s[i] = G->s[i])
#define STW(i) (G->w[i] = v33.w[i])
#define STS(i) (G->s[i] = v33.s[i])
#endif
#define BLOCK_LOAD_ALL BLOCK_LOAD
#define BLOCK_STORE_ALL BLOCK_STORE

/* the subroutines (xlat.py write_funcs) */
extern uint8_t v33_resume;                    /* set: the subroutine called goes on at the state's PS:IP, inside it */
extern volatile uint8_t v33_unwind;            /* set: return up to v33_run(), which goes on from the state's PS:IP */
void v33_call_any(void);                       /* call the code at the state's PS:IP (a call the translator cannot name) */
void v33_irq(void);                            /* take the pending interrupt (entry, its handler, back) */
#ifdef V33_ICOUNT                              /* the PC checker: instructions counted, interrupts and the end by count */
#ifdef V33_SAT                                 /* (its SH-2 run on sh2sim: the host sets the count of the next interrupt) */
typedef uint32_t v33_count_t;
extern v33_count_t v33_irq_at;
#define v33_irq_pending() (v33_icount >= v33_irq_at && m_IF)
#else
typedef uint64_t v33_count_t;
int v33_irq_due(void);
#define v33_irq_pending() (v33_irq_due() && m_IF)
#endif
extern v33_count_t v33_icount, v33_stop_at;
#ifdef V33_COUNT2                              /* (the count's own cost: the same work twice, the difference measured) */
extern v33_count_t v33_icount2, v33_stop_at2;
#define V33_COUNT(n) do { if (v33_icount >= v33_stop_at) V33_STOP(); v33_icount += (n); \
	if (v33_icount2 >= v33_stop_at2) V33_STOP(); v33_icount2 += (n); } while (0)
#else
#define V33_COUNT(n) do { if (v33_icount >= v33_stop_at) V33_STOP(); v33_icount += (n); } while (0)
#endif
/* the end of the PC checker's window: the flags are not stored (not compared), so the count keeps none of them live */
#define V33_STOP() do { BLOCK_STORE_IRQ; v33_unwind = 1; return; } while (0)
#else
extern volatile uint8_t v33_irq_flag;
#define v33_irq_pending() (v33_irq_flag && m_IF)     /* (m_IF: the block's copy where there is one) */
#define V33_COUNT(n) do { } while (0)
#endif
/* the game's wait loop (xlat.py --idle): the PC checker skips its turns to the interrupt; the Saturn waits for it */
void v33_idle(void);
#define V33_IDLE() do { BLOCK_STORE; v33_idle(); BLOCK_LOAD; } while (0)
#if defined(V33_ICOUNT) && !defined(V33_SAT)
extern int v33_exit_line;                      /* (the PC checker: the generated line that unwound last) */
#define V33_EXIT() do { BLOCK_STORE; v33_unwind = 1; v33_exit_line = __LINE__; return; } while (0)
#else
#define V33_EXIT() do { BLOCK_STORE; v33_unwind = 1; return; } while (0)
#endif
/* a return that stores only the fields given (xlat.py: the flags live where it can return to) */
#if defined(V33_FULLCOPY) || defined(V33_GLOBAL)
#define RET_STORE(sts) BLOCK_STORE
#else
#define RET_STORE(sts) do { sts } while (0)
#endif
#define V33_TAIL(fn) do { BLOCK_STORE; fn(); return; } while (0)
#define V33_CALL(fn, rps, rip) do { BLOCK_STORE; fn(); if (v33_unwind) return; BLOCK_LOAD; \
	if (m_s[PS] != (rps) || m_ip != (rip)) V33_EXIT(); } while (0)
/* a call that stores and loads only the given fields (xlat.py: the flags by their liveness) */
/* A call that comes back elsewhere (a callee that returns past data after its call, or one that jumps on through
   a pushed address): the dispatcher runs on, nested (v33_nest), until the V33 stack is back above the call's return
   address; then the place it came back to is checked (lds may hold a switch of the other places it is known to
   return to). call: the C call (a statement); nb: the bytes the call pushed. */
void v33_nest(uint16_t sp_level);
#define V33_NEST(rps, rip, nb) do { if (G->s[PS] != (rps) || G->ip != (rip)) { uint16_t l_ = (uint16_t)(sp_ + (nb)); \
	if ((int16_t)(G->w[SP] - l_) < 0) { v33_nest(l_); if (v33_unwind) return; } } } while (0)
#if defined(V33_FULLCOPY) || defined(V33_GLOBAL)
#define V33_CALL_T(call, rps, rip, nb, sts, lds) do { BLOCK_STORE; { uint16_t sp_ = G->w[SP]; call if (v33_unwind) return; \
	V33_NEST(rps, rip, nb); } BLOCK_LOAD; if (m_s[PS] != (rps) || m_ip != (rip)) V33_EXIT(); } while (0)
#else
#define V33_CALL_T(call, rps, rip, nb, sts, lds) do { sts { uint16_t sp_ = G->w[SP]; call if (v33_unwind) return; \
	V33_NEST(rps, rip, nb); } lds if (m_s[PS] != (rps) || m_ip != (rip)) V33_EXIT_NF(); } while (0)
#endif
/* (an exit after a call that came back elsewhere: the flags are the callee's, in the global struct - not stored) */
#define V33_EXIT_NF() do { BLOCK_STORE_IRQ; v33_unwind = 1; return; } while (0)
/* (MOV to a segment register / POP SS keep the interrupt off until after the next instruction: in a block they set
   no_int only as its last instruction, and the next interrupt point uses it up) */
#ifndef BLOCK_STORE_IRQ
#define BLOCK_STORE_IRQ BLOCK_STORE            /* (xlat.py's functions: all but the flags, dead at an interrupt point) */
#endif
#ifdef V33_HOST_AT                             /* (the PC host, docs/17: each interrupt point reached - to give an
                                                  interrupt MAME took outside the wait loops where MAME took it) */
void v33_host_at(uint16_t ps, uint16_t ip);
int v33_host_step(void);
#define V33_AT_HOOK(ps, ip) v33_host_at(ps, ip)
#else
#define V33_AT_HOOK(ps, ip) ((void)0)
#endif
#define V33_IRQ_POINT(ps, ip) do { V33_AT_HOOK(ps, ip); if (m_no_interrupt) m_no_interrupt = 0; \
	else if (v33_irq_pending()) { m_ip = (ip); BLOCK_STORE_IRQ; v33_irq(); if (v33_unwind) return; BLOCK_LOAD; } } while (0)

/* hand-written functions (nat/, docs/11): the same work as the translation, with the registers in locals and no
   flags. At an interrupt point, or near the checker's window end, a hand-written function hands over to the
   translation (<name>_x, entered with v33_resume at a block where no flag is live), which goes on exactly. */
#ifdef V33_ICOUNT
#define NAT_COUNT(n) (v33_icount += (n))
#define NAT_NEAR_STOP(n) (v33_icount + (n) >= v33_stop_at)
#else
#define NAT_COUNT(n) ((void)0)
#define NAT_NEAR_STOP(n) 0
#endif
#define NAT_BUSY(n) (m_no_interrupt || v33_irq_pending() || NAT_NEAR_STOP(n))

#ifdef V33_STATS
extern unsigned long v33_st_sp_odd;
#define V33_SPCHK() do { if (m_w[SP] & 1) v33_st_sp_odd++; } while (0)
#else
#define V33_SPCHK() ((void)0)
#endif
#define PUSH(v) { m_w[SP] = (uint16_t)(m_w[SP] - 2); V33_SPCHK(); ww(V33_SSB + m_w[SP], (uint16_t)(v)); }
#define POPV(var) { V33_SPCHK();  m_w[SP] = (uint16_t)(m_w[SP] + 2); var = rw(V33_SSB + ((m_w[SP] - 2) & 0xffff)); }

#endif
