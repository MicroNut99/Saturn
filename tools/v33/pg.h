/* pg.h - the paged translated code (pg.c, pg_s.s; R-Type Leo Saturn docs/35) */
#ifndef PG_H
#define PG_H
#include <stdint.h>
struct pg_stat { uint32_t loads, bytes, soft, gc, dropped, moved, pins, ticks, reread, repair, rblocks, high, size, pinned, far; uint16_t far_id[32]; uint32_t disc; };   /* (far_id: the last far pieces read, a ring; disc: pieces and blocks read from the disc into RAM, docs/45) */
extern struct pg_stat pg_stat;
extern uint32_t pg_stack_top;                 /* the top of the stack that runs the translated code */
void pg_init(uint32_t cache_lo, uint32_t cache_hi);
void pg_tables(void);                         /* the resume entries' hash (once, the store in place) */
void pg_tick(void);                           /* the ages' pass (never from an interrupt) */
uint32_t pg_load(uint32_t id, const uint32_t *sp);
uint32_t pg_find_res(uint32_t ps, uint32_t ip);
uint32_t pg_find_fn(uint32_t ps, uint32_t ip);   /* pg_s.s: a function's entry (its veneer if paged), 0 none */
void gen_call(uint32_t entry);                /* pg_s.s: a function from C */
void gen_call_res(uint32_t at);               /* pg_s.s: a block resumed from C */
#endif
