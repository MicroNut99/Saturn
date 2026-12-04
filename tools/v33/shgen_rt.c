/* shgen_rt.c - the C part of shgen.py's runtime (docs/12): a call that came back elsewhere (V33_NEST) */
#include "rt.h"
/* the stack below the call's level: the nested dispatcher until it is back; 1 when the call is back at rps:rip */
int gen_nest(uint32_t level, uint32_t rps, uint32_t rip)
{
	if (m_s[PS] != rps || m_ip != rip) {
		if ((int16_t)(m_w[SP] - (uint16_t)level) < 0) { v33_nest((uint16_t)level); if (v33_unwind) return 0; }
	}
	return m_s[PS] == rps && m_ip == rip;
}
