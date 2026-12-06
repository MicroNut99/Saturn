/* rt_run.c - running the translated V33 program (R-Type Leo Saturn, docs/04): the dispatcher, the interrupt entry,
   the calls the translator cannot name. Plain C, for the PC checker and the Saturn. */
#include "rt.h"

#ifndef V33_UNWIND_SYM                         /* (shgen.py --paged: a byte of the state struct, the linker's --defsym _v33_unwind=_v33+82) */
volatile uint8_t v33_unwind;
#endif
#if defined(V33_ICOUNT) && !defined(V33_SAT)
#include <stdio.h>
#include <stdlib.h>
void v33_ss_bad(void) { fprintf(stderr, "v33: SS set to %04x, not xlat.py --ss's constant\n", (unsigned)m_s[SS]); exit(3); }
#else
void v33_ss_bad(void) { for (;;) ; }           /* (xlat.py --ss: never - the game sets SS once, to the constant) */
#endif
uint8_t v33_resume;
#if defined(V33_ICOUNT) && !defined(V33_SAT)
int v33_exit_line;
#endif
int v33_no_funcs;                              /* (the PC checker's reference: blocks only) */
uint16_t v33_idle_ps = 0xffff, v33_idle_ip, v33_idle_ip2 = 0xffff;   /* the wait loop (as xlat.py --idle) */
struct v33_fn { uint16_t ps, ip; void (*f)(void); };
struct v33_blk { uint16_t ps, ip, n, irq_ok, live; void (*f)(void); };
/* V33_PAGED (shgen.py --paged, pg.c - docs/35): a function is its entry's address (its veneer when it is a piece of
   the store), found in shgen.py's gen_ftab; a resume entry is an address pg.c gives, its piece brought into RAM */
#ifdef V33_PAGED
#include "pg.h"
typedef uint32_t fn_t;
#define FN_CALL(f) gen_call(f)
#define RES_CALL(f) gen_call_res(f)
#else
typedef void (*fn_t)(void);
#define FN_CALL(f) (f)()
#define RES_CALL(f) (f)()
extern const struct v33_fn v33_fn[];
extern const int v33_n_fn;
extern const struct v33_fn v33_res[];
extern const int v33_n_res;
#endif
extern const struct v33_blk v33_blk[];
extern const int v33_n_blk;
int v33_irq_vector(void);                      /* the interrupt controller's vector (the bus) */
#ifdef V33_IRQ_DONE
void V33_IRQ_DONE(void);
#endif
#if defined(V33_ICOUNT) && !defined(V33_SAT)
void v33_dispatch_note(uint16_t ps, uint16_t ip, int line);   /* (the PC checker: where the dispatcher went on from) */
#endif

/* lookups: an open-addressing hash of PS:IP */
#ifndef V33_HBITS
#define V33_HBITS 15
#endif
#define HBITS V33_HBITS
/* (V33_NO_BLK: a build with no blocks of their own - shgen.py's game build, every block in a function: no table of
   them, 16 KB of RAM-H - docs/33) */
#ifdef V33_PAGED
#elif defined(V33_NO_BLK)
static int16_t h_fn[1 << HBITS];
#else
static int16_t h_fn[1 << HBITS], h_blk[1 << HBITS];
#endif
/* (the resume entries - a block where a function goes on - can be many more than the functions: shgen.py's whole game
   has ~18,000. V33_HRES_AT: their table, 2^V33_HRES_BITS entries, at a fixed address - the Saturn's build: the cart) */
#ifndef V33_HRES_BITS
#define V33_HRES_BITS HBITS
#endif
#ifdef V33_PAGED
#elif defined(V33_HRES_AT)
#define h_res ((int16_t *)(V33_HRES_AT))
#else
static int16_t h_res[1 << V33_HRES_BITS];
#endif
static unsigned hash(uint32_t k) { return (k * 2654435761u) >> (32 - HBITS); }
static unsigned hash_res(uint32_t k) { return (k * 2654435761u) >> (32 - V33_HRES_BITS); }
#ifdef V33_PAGED
void v33_tables(void) { pg_tables(); }
static fn_t find_fn(uint16_t ps, uint16_t ip) { return pg_find_fn(ps, ip); }
static fn_t find_res(uint16_t ps, uint16_t ip) { return pg_find_res(ps, ip); }
#else
void v33_tables(void)
{
	for (int i = 0; i < (1 << HBITS); i++) h_fn[i] = -1;
#ifndef V33_NO_BLK
	for (int i = 0; i < (1 << HBITS); i++) h_blk[i] = -1;
#endif
	for (int i = 0; i < (1 << V33_HRES_BITS); i++) h_res[i] = -1;
	for (int i = 0; i < v33_n_res; i++) { unsigned h = hash_res((uint32_t)v33_res[i].ps << 16 | v33_res[i].ip); while (h_res[h] >= 0) h = (h + 1) & ((1 << V33_HRES_BITS) - 1); h_res[h] = (int16_t)i; }
	for (int i = 0; i < v33_n_fn; i++) { unsigned h = hash((uint32_t)v33_fn[i].ps << 16 | v33_fn[i].ip); while (h_fn[h] >= 0) h = (h + 1) & ((1 << HBITS) - 1); h_fn[h] = (int16_t)i; }
#ifndef V33_NO_BLK
	for (int i = 0; i < v33_n_blk; i++) { unsigned h = hash((uint32_t)v33_blk[i].ps << 16 | v33_blk[i].ip); while (h_blk[h] >= 0) h = (h + 1) & ((1 << HBITS) - 1); h_blk[h] = (int16_t)i; }
#endif
}
static fn_t find_fn(uint16_t ps, uint16_t ip)
{
	uint32_t k = (uint32_t)ps << 16 | ip; unsigned h = hash(k);
	while (h_fn[h] >= 0) { const struct v33_fn *f = &v33_fn[h_fn[h]]; if (f->ps == ps && f->ip == ip) return f->f; h = (h + 1) & ((1 << HBITS) - 1); }
	return 0;
}
static fn_t find_res(uint16_t ps, uint16_t ip)
{
	uint32_t k = (uint32_t)ps << 16 | ip; unsigned h = hash_res(k);
	while (h_res[h] >= 0) { const struct v33_fn *f = &v33_res[h_res[h]]; if (f->ps == ps && f->ip == ip) return f->f; h = (h + 1) & ((1 << V33_HRES_BITS) - 1); }
	return 0;
}
#endif
/* a subroutine that code outside the translation may call (xlat.py --open): its returns keep every flag */
extern const uint32_t v33_open[];
extern const int v33_n_open;
int v33_is_open(uint16_t ps, uint16_t ip)
{
	uint32_t k = (uint32_t)ps << 16 | ip; int lo = 0, hi = v33_n_open - 1;
	while (lo <= hi) { int m = (lo + hi) >> 1; if (v33_open[m] == k) return 1; if (v33_open[m] < k) lo = m + 1; else hi = m - 1; }
	return 0;
}
int v33_has_fn(uint16_t ps, uint16_t ip) { return find_fn(ps, ip) != 0; }   /* (a subroutine of the translation starts there) */
static const struct v33_blk *find_blk(uint16_t ps, uint16_t ip)
{
#ifdef V33_NO_BLK
	(void)ps; (void)ip; return 0;
#else
	unsigned h = hash((uint32_t)ps << 16 | ip);
	while (h_blk[h] >= 0) { const struct v33_blk *b = &v33_blk[h_blk[h]]; if (b->ps == ps && b->ip == ip) return b; h = (h + 1) & ((1 << HBITS) - 1); }
	return 0;
#endif
}

/* MAME's nec_interrupt(): the flags, PS and IP pushed, IF and TF cleared, the vector's handler entered */
static void irq_entry(int vector)
{
	uint16_t f = v33_psw(); PUSH(f);
	m_TF = m_IF = 0; m_MF = 1;
	uint16_t off = rw((uint32_t)vector * 4), seg = rw((uint32_t)vector * 4 + 2);
	PUSH(m_s[PS]); PUSH(m_ip);
	m_ip = off; m_s[PS] = seg;
}
void v33_irq(void)
{
	uint16_t rps = m_s[PS], rip = m_ip, rsp = m_w[SP];
	int vec = v33_irq_vector();
#ifdef V33_HOST_AT
	if (vec < 0) { v33_unwind = 1; return; }      /* (the PC host: no interrupt - back to the dispatcher, docs/17) */
#else
	if (vec < 0) return;                          /* (the board has none to give now: the program goes on - docs/32) */
#endif
	irq_entry(vec);
	fn_t h = v33_no_funcs ? 0 : find_fn(m_s[PS], m_ip);
	if (!h) {
		v33_unwind = 1;
#if defined(V33_ICOUNT) && !defined(V33_SAT)
		v33_exit_line = -2;
#endif
		return;
	}
	FN_CALL(h);
	if (v33_unwind) return;
	if ((m_s[PS] != rps || m_ip != rip) && (int16_t)(m_w[SP] - rsp) < 0) { v33_nest(rsp); if (v33_unwind) return; }
	if (m_s[PS] != rps || m_ip != rip || m_w[SP] != rsp) v33_unwind = 1;
#ifdef V33_IRQ_DONE
	else V33_IRQ_DONE();                          /* (the handler has returned: the Saturn's glue.c, docs/32) */
#endif
}
void v33_call_any(void)
{
	fn_t f = find_fn(m_s[PS], m_ip);
	if (f) FN_CALL(f);   /* (else nothing: the caller sees PS:IP not back and runs the dispatcher nested) */
}

/* the dispatcher: a subroutine where one starts, a block inside one (resumed), else a block. Top level (nest < 0):
   until stop() says so. Nested (v33_nest): until the V33 stack is back at or above the level; stop() there unwinds
   every C caller (v33_unwind) up to the top. */
static int (*run_stop)(void);
static void run(int nested, uint16_t level)
{
	for (;;) {
		if (run_stop()) { if (nested) v33_unwind = 1; return; }
		if (nested && (int16_t)(m_w[SP] - level) >= 0) { v33_unwind = 0; return; }
		v33_unwind = 0;
#ifdef V33_HOST_AT
		if (v33_host_step()) continue;          /* (the PC host: MAME's core runs to MAME's place of an interrupt) */
#endif
#if defined(V33_ICOUNT) && !defined(V33_SAT)
		v33_dispatch_note(m_s[PS], m_ip, v33_exit_line); v33_exit_line = 0;
#endif
		fn_t f = v33_no_funcs ? 0 : find_fn(m_s[PS], m_ip);
		if (f) { FN_CALL(f); continue; }
		if (!v33_no_funcs && (f = find_res(m_s[PS], m_ip))) { v33_resume = 1; RES_CALL(f); continue; }
		const struct v33_blk *b = find_blk(m_s[PS], m_ip);
		if (b && m_s[PS] == v33_idle_ps && (m_ip == v33_idle_ip || m_ip == v33_idle_ip2)) v33_idle();
		if (b) {
			if (b->irq_ok) { V33_AT_HOOK(b->ps, b->ip); if (m_no_interrupt) m_no_interrupt = 0; else if (v33_irq_pending()) { int vec = v33_irq_vector(); if (vec >= 0) irq_entry(vec); continue; } }
#ifdef V33_ICOUNT
			v33_icount += b->n;
#endif
			b->f(); continue;
		}
		v33_fallback(((uint32_t)m_s[PS] << 4) + m_ip);
#ifdef V33_ICOUNT
		v33_icount++;
#endif
	}
}
void v33_nest(uint16_t level) { run(1, level); }
void v33_run(int (*stop)(void)) { run_stop = stop; run(0, 0); }
