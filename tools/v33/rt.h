/* rt.h - the state the translated V33 code works on (R-Type Leo Saturn, docs/03).
   The flags are kept as MAME's nec core keeps them (src/devices/cpu/nec/necmacro.h, necpriv.ipp; BSD-3-Clause,
   copyright-holders: Bryan McPhail): a value per flag, the flag read from it when needed, so every flag - the
   undefined ones too - comes out as MAME's. Plain C, for gcc on the PC and sh-elf gcc on the Saturn: no aliasing of
   the byte registers (the SH-2 is big-endian). */
#ifndef V33_RT_H
#define V33_RT_H
#include <stdint.h>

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

/* the bus (the PC checker's or the Saturn's) */
#ifdef V33_SAT
/* the Saturn's: the V33's 1 MB in one block, each 16-bit word with its two bytes swapped (the byte at V33 address a is
   at a ^ 1), so an even word is one big-endian load. A write below VRAM (the ROM) or to page F (sprite RAM, palette and
   the sprite and video control registers) goes to a function. */
extern uint8_t *v33_mem;
void v33_wb_slow(uint32_t a, uint8_t d);
static inline __attribute__((always_inline)) uint8_t rb(uint32_t a) { return v33_mem[a ^ 1]; }
static inline __attribute__((always_inline)) void wb(uint32_t a, uint8_t d) {
	if (__builtin_expect(a - 0xd0000 < 0x20000, 1)) v33_mem[a ^ 1] = d; else v33_wb_slow(a, d);
}
static inline __attribute__((always_inline)) uint16_t rw(uint32_t a) {
	a &= 0xfffff;
	if (__builtin_expect(!(a & 1), 1)) return *(const uint16_t *)(v33_mem + a);
	return (uint16_t)(v33_mem[a - 1] | (v33_mem[((a + 1) & 0xfffff) ^ 1] << 8));
}
static inline __attribute__((always_inline)) void ww(uint32_t a, uint16_t d) {
	a &= 0xfffff;
	if (__builtin_expect(!(a & 1) && a - 0xd0000 < 0x20000, 1)) { *(uint16_t *)(v33_mem + a) = d; return; }
	wb(a, (uint8_t)d); wb((a + 1) & 0xfffff, (uint8_t)(d >> 8));
}
#else
uint8_t rb(uint32_t a);
void wb(uint32_t a, uint8_t d);
static inline uint16_t rw(uint32_t a) { return (uint16_t)(rb(a & 0xfffff) | (rb((a + 1) & 0xfffff) << 8)); }
static inline void ww(uint32_t a, uint16_t d) { wb(a & 0xfffff, (uint8_t)d); wb((a + 1) & 0xfffff, (uint8_t)(d >> 8)); }
#endif
uint16_t io_rw(uint32_t p);
uint8_t io_rb(uint32_t p);
void io_ww(uint32_t p, uint16_t d);
void io_wb(uint32_t p, uint8_t d);
void v33_fallback(uint32_t linear);  /* an instruction the translator does not do: MAME's core runs it */


/* the byte registers: AL AH CL CH DL DH BL BH = 0..7 (macros: a block's local copies of the state are used) */
#define GB(i) (((i) & 1) ? (uint8_t)(m_w[(i) >> 1] >> 8) : (uint8_t)m_w[(i) >> 1])
#define SB(i, v) do { uint8_t sb_v_ = (uint8_t)(v); if ((i) & 1) m_w[(i) >> 1] = (uint16_t)((m_w[(i) >> 1] & 0x00ff) | (sb_v_ << 8)); else m_w[(i) >> 1] = (uint16_t)((m_w[(i) >> 1] & 0xff00) | sb_v_); } while (0)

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
#define BLOCK_DECL struct v33_state v33
#define BLOCK_LOAD do { v33 = *G; } while (0)
#define BLOCK_STORE do { *G = v33; } while (0)
#define BLOCK_ENTER BLOCK_DECL; BLOCK_LOAD
#define BLOCK_LOAD_ALL BLOCK_LOAD
#define BLOCK_STORE_ALL BLOCK_STORE

#define PUSH(v) { m_w[SP] -= 2; ww(((uint32_t)m_s[SS] << 4) + m_w[SP], (uint16_t)(v)); }
#define POPV(var) { m_w[SP] += 2; var = rw(((uint32_t)m_s[SS] << 4) + ((m_w[SP] - 2) & 0xffff)); }

#endif
