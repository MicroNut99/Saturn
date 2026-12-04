// v33.cpp - MAME's nec core (BSD-3-Clause, copyright-holders: Bryan McPhail) around v33.h's class.
// Taken from MAME 0.264's nec.cpp: fetch/prefetch, the interrupt entry, device_start/device_reset's state and the
// execute loop's body; MAME's device framework (state export, save states, address spaces) is left out.
#include "v33.h"

#ifdef V33_QUIET
#define logerror(...) ((void)0)
#else
#define logerror(...) fprintf(stderr, __VA_ARGS__)
#endif

#include "mame/necpriv.ipp"

void nec_common_device::prefetch() { m_prefetch_count--; }

void nec_common_device::do_prefetch(int previous_ICount)
{
	int diff = previous_ICount - (int)m_icount;
	while (m_prefetch_count < 0) {
		m_prefetch_count++;
		if (diff > m_prefetch_cycles) diff -= m_prefetch_cycles;
		else m_icount -= m_prefetch_cycles;
	}
	if (m_prefetch_reset) { m_prefetch_count = 0; m_prefetch_reset = 0; return; }
	while (diff >= m_prefetch_cycles && m_prefetch_count < m_prefetch_size) { diff -= m_prefetch_cycles; m_prefetch_count++; }
}

uint8_t nec_common_device::fetch() { prefetch(); return m_dr8((Sreg(PS) << 4) + m_ip++); }
uint16_t nec_common_device::fetchword() { uint16_t r = fetch(); r |= (fetch() << 8); return r; }

#include "mame/necinstr.h"
#include "mame/necmacro.h"
#include "mame/necea.h"
#include "mame/necmodrm.h"

static uint8_t parity_table[256];

uint8_t nec_common_device::fetchop() { prefetch(); return m_dr8((Sreg(PS) << 4) + m_ip++); }

void nec_common_device::reset()
{
	memset(&m_regs.w, 0, sizeof(m_regs.w));
	m_ip = 0; m_prev_ip = 0;
	m_TF = 0; m_IF = 0; m_DF = 0; m_MF = 1; m_em = 1;
	m_SignVal = 0; m_AuxVal = 0; m_OverVal = 0; m_ZeroVal = 1; m_CarryVal = 0; m_ParityVal = 1;
	m_pending_irq = 0; m_nmi_state = 0; m_irq_state = 0; m_poll_state = 1; m_halted = 0;
	m_xa = false;
	Sreg(PS) = 0xffff; Sreg(SS) = 0; Sreg(DS0) = 0; Sreg(DS1) = 0;
	CHANGE_PC;
}

void nec_common_device::nec_interrupt(unsigned int_num, int source)
{
	uint32_t dest_seg, dest_off;
	i_pushf();
	m_TF = m_IF = 0;
	m_MF = 1;
	if (source == INT_IRQ) int_num = standard_irq_callback(0, PC());
	debugger_exception_hook(int_num);
	dest_off = read_mem_word(int_num * 4);
	dest_seg = read_mem_word(int_num * 4 + 2);
	PUSH(Sreg(PS));
	PUSH(m_ip);
	m_prev_ip = m_ip = (WORD)dest_off;
	Sreg(PS) = (WORD)dest_seg;
	CHANGE_PC;
}

void nec_common_device::nec_trap() { (this->*s_nec_instruction[fetchop()])(); nec_interrupt(NEC_TRAP_VECTOR, BRK); }

void nec_common_device::nec_brk(unsigned int_num)
{
	if (m_chip_type != V33_TYPE) { m_em = 0; m_MF = 0; i_pushf(); PUSH(Sreg(PS)); PUSH(m_ip); }
	m_prev_ip = m_ip = read_mem_word(int_num * 4);
	Sreg(PS) = read_mem_word(int_num * 4 + 2);
	CHANGE_PC;
}

void nec_common_device::external_int()
{
	if (m_pending_irq & NMI_IRQ) { nec_interrupt(NEC_NMI_VECTOR, NMI_IRQ); m_pending_irq &= ~NMI_IRQ; }
	else if (m_pending_irq) { nec_interrupt((uint32_t)-1, INT_IRQ); m_irq_state = CLEAR_LINE; m_pending_irq &= ~INT_IRQ; }
}

#include "mame/necinstr.hxx"
#include "mame/nec80inst.hxx"

void nec_common_device::set_int_line(int state)
{
	m_irq_state = state;
	if (state == CLEAR_LINE) m_pending_irq &= ~INT_IRQ;
	else { m_pending_irq |= INT_IRQ; m_halted = 0; }
}

void nec_common_device::start()
{
	unsigned int i, j, c;
	static const WREGS wreg_name[8] = { AW, CW, DW, BW, SP, BP, IX, IY };
	static const BREGS breg_name[8] = { AL, CL, DL, BL, AH, CH, DH, BH };
	for (i = 0; i < 256; i++) { for (j = i, c = 0; j > 0; j >>= 1) if (j & 1) c++; parity_table[i] = !(c & 1); }
	for (i = 0; i < 256; i++) { Mod_RM.reg.b[i] = breg_name[(i & 0x38) >> 3]; Mod_RM.reg.w[i] = wreg_name[(i & 0x38) >> 3]; }
	for (i = 0xc0; i < 0x100; i++) { Mod_RM.RM.w[i] = wreg_name[i & 7]; Mod_RM.RM.b[i] = breg_name[i & 7]; }
	m_no_interrupt = 0; m_prefetch_count = 0; m_prefetch_reset = 0; m_prefix_base = 0; m_seg_prefix = 0;
	m_EA = 0; m_EO = 0; m_E16 = 0; m_debugger_temp = 0; m_ip = 0; m_prev_ip = 0;
	m_prefetch_size = 6; m_prefetch_cycles = 1;     // the V33's (MAME: v33_base_device(..., true, 6, 1, V33_TYPE))
	m_icount = 0;
	memset(m_regs.w, 0, sizeof(m_regs.w)); memset(m_sregs, 0, sizeof(m_sregs)); memset(m_v33_transtable, 0, sizeof(m_v33_transtable));
}

void nec_common_device::step()
{
	m_prev_ip = m_ip;
	if (m_pending_irq && m_no_interrupt == 0) {
		if (m_pending_irq & NMI_IRQ) external_int();
		else if (m_IF) external_int();
	}
	if (m_no_interrupt) m_no_interrupt--;
	int prev_ICount = m_icount;
	if (m_MF) (this->*s_nec_instruction[fetchop()])();
	else (this->*s_nec80_instruction[fetchop()])();
	do_prefetch(prev_ICount);
}

uint16_t nec_common_device::psw() { return CompressFlags(); }
void nec_common_device::set_psw(uint16_t f) { ExpandFlags(f); }

void nec_common_device::get_state(struct v33_state *st)
{
	for (int i = 0; i < 8; i++) st->w[i] = m_regs.w[i];
	for (int i = 0; i < 4; i++) st->s[i] = m_sregs[i];
	st->ip = m_ip; st->no_int = m_no_interrupt;
	st->SignVal = m_SignVal; st->AuxVal = m_AuxVal; st->OverVal = m_OverVal; st->ZeroVal = m_ZeroVal;
	st->CarryVal = m_CarryVal; st->ParityVal = m_ParityVal; st->TF = m_TF; st->IF = m_IF; st->DF = m_DF; st->MF = m_MF;
}
void nec_common_device::put_state(const struct v33_state *st)
{
	for (int i = 0; i < 8; i++) m_regs.w[i] = st->w[i];
	for (int i = 0; i < 4; i++) m_sregs[i] = st->s[i];
	m_ip = st->ip; m_no_interrupt = st->no_int;
	m_SignVal = st->SignVal; m_AuxVal = st->AuxVal; m_OverVal = st->OverVal; m_ZeroVal = st->ZeroVal;
	m_CarryVal = st->CarryVal; m_ParityVal = st->ParityVal; m_TF = st->TF; m_IF = st->IF; m_DF = st->DF; m_MF = st->MF;
}
