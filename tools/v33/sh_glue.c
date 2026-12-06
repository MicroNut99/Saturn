/* sh_glue.c - the globals the translated code needs on the SH-2, for the PC checker's SH-2 run (xcheck SH=1) and,
   later, the Saturn build. */
#include "rt.h"
struct v33_state v33;
const uint8_t v33_parity[256] = {
#define P2(n) n, n ^ 1, n ^ 1, n
#define P4(n) P2(n), P2(n ^ 1), P2(n ^ 1), P2(n)
#define P6(n) P4(n), P4(n ^ 1), P4(n ^ 1), P4(n)
	P6(1), P6(0), P6(0), P6(1)
};

#ifdef V33_ICOUNT
/* the function mode's SH-2 run (xcheck SHF=1): the count, the interrupt's count and the end set by the host */
#ifndef V33_CSTATE                    /* (shgen.py's build: in the state struct - shgen_build.sh's --defsym) */
v33_count_t v33_icount, v33_stop_at, v33_irq_at = 0xffffffffu;
#endif
#ifdef V33_COUNT2
#ifndef V33_CSTATE
v33_count_t v33_icount2, v33_stop_at2 = 0xffffffffu;
#endif
#endif
void v33_tables(void);
void v33_run(int (*stop)(void));
static int sh_stop(void) { return v33_icount >= v33_stop_at; }
#ifdef V33_PAGED                      /* (shgen.py --paged, pg.c: the checker's cache, PG_CACHE_KB - small, to try it hard) */
#include "pg.h"
#ifndef PG_CACHE_KB
#define PG_CACHE_KB 96
#endif
static uint32_t pg_cache[PG_CACHE_KB * 256];
void sh_run(void) { pg_stack_top = (uint32_t)__builtin_frame_address(0); pg_init((uint32_t)pg_cache, (uint32_t)(pg_cache + PG_CACHE_KB * 256)); v33_run(sh_stop); }
#else
void sh_run(void) { v33_run(sh_stop); }
#endif
#endif

/* (no C library here: what gcc calls on its own) */
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }

/* a byte write outside the V33's RAM fast path (rt.h wb): as the PC checker's bus does it - the ROM and the reset
   area ignore it, the rest is plain memory (the Saturn's will also hand page F, the video's, to the picture) */
void v33_wb_slow(uint32_t a, uint8_t d)
{
	a &= 0xfffff;
	if (a < 0xc0000 || a >= 0xffff0) return;
	v33_mem[a ^ 1] = d;
}
