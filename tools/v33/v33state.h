/* v33state.h - the V33's state as the translated code keeps it (rt.h), in one struct (one base register on the
   SH-2). The flags are MAME's flag values (see rt.h). */
#ifndef V33STATE_H
#define V33STATE_H
#include <stdint.h>
struct v33_state {
#ifdef V33_W16
	uint16_t w[8];                 /* AW CW DW BW SP BP IX IY */
	uint16_t s[4];                 /* DS1 PS SS DS0 */
#else                                  /* (the default: 32 bits each, always below 0x10000 - one SH-2 load, any register) */
	uint32_t w[8];                 /* AW CW DW BW SP BP IX IY */
	uint32_t s[4];                 /* DS1 PS SS DS0 */
#endif
	uint16_t ip;
	int32_t SignVal;
	uint32_t AuxVal, OverVal, ZeroVal, CarryVal, ParityVal;
	uint8_t TF, IF, DF, MF, no_int;
	uint8_t irq_pend;              /* (shgen.py's game build: v33_irq_flag, beside no_int - one word read checks both) */
	uint32_t sb[4];                /* (shgen.py's code: each segment's base, s[i] << 4, kept beside it - docs/12) */
	uint32_t icount, stop_at, irq_at, icount2, stop_at2;   /* (shgen.py's build: the checker's count here, near GBR - docs/12) */
};
#endif
