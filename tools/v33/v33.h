// v33.h - the NEC V33 on the PC: MAME's nec core (src/devices/cpu/nec, MAME 0.264, BSD-3-Clause,
// copyright-holders: Bryan McPhail; the files in mame/ are MAME's, unchanged) in a class of its own, with no MAME
// around it. It is the reference the translated code is checked against (R-Type Leo Saturn, docs/03).
//
// What is ours: this class's frame (the members MAME's device class has, the bus, step()), taken from nec.cpp and
// nec.h with MAME's device framework left out. The instructions, the effective addresses, the flags and the
// interrupt entry are MAME's code as it is.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "v33state.h"

typedef uint8_t BYTE; typedef uint16_t WORD;
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint32_t offs_t;
#define NATIVE_ENDIAN_VALUE_LE_BE(le, be) (le)
#define CLEAR_LINE 0
#define ASSERT_LINE 1

struct v33_bus {                                    // the M92's buses as the main CPU sees them
	virtual u8 read_byte(offs_t a) = 0;
	virtual void write_byte(offs_t a, u8 d) = 0;
	u16 read_word_unaligned(offs_t a) { return read_byte(a) | (read_byte((a + 1) & 0xfffff) << 8); }
	void write_word_unaligned(offs_t a, u16 d) { write_byte(a, d & 0xff); write_byte((a + 1) & 0xfffff, d >> 8); }
	virtual u8 io_rb(offs_t a) = 0;
	virtual u16 io_rw(offs_t a) = 0;
	virtual void io_wb(offs_t a, u8 d) = 0;
	virtual void io_ww(offs_t a, u16 d) = 0;
	virtual int irq_vector() = 0;                   // the vector the interrupt controller gives
	virtual ~v33_bus() {}
};

class nec_common_device {
public:
	explicit nec_common_device(v33_bus *bus) : m_program(bus), m_chip_type(0) { start(); reset(); }

	// MAME's device_start() / device_reset() (the parts that set the core's state)
	void start();
	void reset();
	// one instruction, as MAME's execute_run() loop body: a pending interrupt first, then the instruction
	void step();
	void set_int_line(int state);

	union necbasicregs { uint16_t w[8]; uint8_t b[16]; };
	necbasicregs m_regs;
	uint16_t m_sregs[4];
	uint16_t m_ip, m_prev_ip;
	int32_t m_SignVal;
	uint32_t m_AuxVal, m_OverVal, m_ZeroVal, m_CarryVal, m_ParityVal;
	uint8_t m_TF, m_IF, m_DF, m_MF;
	uint32_t m_pending_irq, m_nmi_state, m_irq_state, m_poll_state;
	uint8_t m_no_interrupt, m_halted;
	v33_bus *m_program;
	int m_icount;
	uint8_t m_prefetch_size, m_prefetch_cycles;
	int8_t m_prefetch_count;
	uint8_t m_prefetch_reset;
	const uint32_t m_chip_type;
	uint32_t m_prefix_base;
	uint8_t m_seg_prefix;
	uint32_t m_EA;
	uint16_t m_EO, m_E16;
	uint32_t m_debugger_temp;
	uint8_t m_em;
	bool m_xa;
	uint16_t m_v33_transtable[64];

	uint16_t psw();                                 // MAME's CompressFlags()
	void get_state(struct v33_state *st);           // the core's state in the translated code's struct (v33state.h)
	void put_state(const struct v33_state *st);
	void set_psw(uint16_t f);                       // MAME's ExpandFlags()

	typedef void (nec_common_device::*nec_ophandler)();
	typedef uint32_t (nec_common_device::*nec_eahandler)();
	static const nec_ophandler s_nec_instruction[256];
	static const nec_ophandler s_nec80_instruction[256];
	static const nec_eahandler s_GetEA[192];

	offs_t v33_translate(offs_t addr) { return m_xa ? (uint32_t(m_v33_transtable[(addr >> 14) & 63]) << 14 | (addr & 0x03fff)) : (addr & 0xfffff); }
	u8 io_read_byte(offs_t a) { return m_program->io_rb(a); }
	u16 io_read_word(offs_t a) { return m_program->io_rw(a); }
	void io_write_byte(offs_t a, u8 v) { m_program->io_wb(a, v); }
	void io_write_word(offs_t a, u16 v) { m_program->io_ww(a, v); }
	int standard_irq_callback(int, offs_t) { return m_program->irq_vector(); }
	void debugger_exception_hook(int) {}
	u8 m_dr8(offs_t a) { return m_program->read_byte(v33_translate(a)); }

	inline void prefetch();
	void do_prefetch(int previous_ICount);
	inline uint8_t fetch();
	inline uint16_t fetchword();
	uint8_t fetchop();
	void nec_interrupt(unsigned int_num, int source);
	void nec_trap();
	void nec_brk(unsigned int_num);
	void external_int();
#include "mame/decl.inc"
};
