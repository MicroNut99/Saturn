/* sh_glue.c - the globals the translated code needs on the SH-2, for the PC checker's SH-2 run (xcheck SH=1) and,
   later, the Saturn build. */
#include "rt.h"
struct v33_state v33;
uint8_t *v33_mem;
const uint8_t v33_parity[256] = {
#define P2(n) n, n ^ 1, n ^ 1, n
#define P4(n) P2(n), P2(n ^ 1), P2(n ^ 1), P2(n)
#define P6(n) P4(n), P4(n ^ 1), P4(n ^ 1), P4(n)
	P6(1), P6(0), P6(0), P6(1)
};
