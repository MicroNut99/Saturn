/* v33state.h - the V33's state as the translated code keeps it (rt.h), in one struct (one base register on the
   SH-2). The flags are MAME's flag values (see rt.h). */
#ifndef V33STATE_H
#define V33STATE_H
#include <stdint.h>
struct v33_state {
	uint16_t w[8];                 /* AW CW DW BW SP BP IX IY */
	uint16_t s[4];                 /* DS1 PS SS DS0 */
	uint16_t ip;
	int32_t SignVal;
	uint32_t AuxVal, OverVal, ZeroVal, CarryVal, ParityVal;
	uint8_t TF, IF, DF, MF, no_int;
};
#endif
