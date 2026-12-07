/* pg_conf.h - pg.c on the Saturn (docs/35): the store is the cart (COLD.BIN at 0x02400000), read past the CPU's cache;
   the A-bus is one CPU's at a time (pgs.c); a piece whose sums stay wrong is read again from the CD; the resume
   entries' hash is in VDP2 VRAM 0x20000-0x2FFFF (free above the tile cells), as up to V15 */
#ifndef PG_CONF_H
#define PG_CONF_H
#include <stdint.h>
#define PG_RD(off) ((const volatile uint32_t *)(0x22400000u + (off)))
#define PG_RDC(off) ((const volatile uint32_t *)(0x02400000u + (off)))   /* (the first read: through the cache, a line of 16 bytes at a time) */
void gm_abus_lock(void);
void gm_abus_unlock(void);
#define PG_LOCK() gm_abus_lock()
#define PG_UNLOCK() gm_abus_unlock()
int gm_cart_repair(uint32_t off, uint32_t n);
#define PG_REPAIR(off, n) gm_cart_repair(off, n)
int gm_far_read(uint32_t off, uint32_t *hdr, uint32_t n, uint32_t *body);
#define PG_FAR(off, h, n, d) gm_far_read(off, h, n, d)
int gm_disc_read(uint32_t off, void *d1, uint32_t n1, void *d2, uint32_t n2);
#define PG_DISC(off, d1, n1, d2, n2) gm_disc_read(off, d1, n1, d2, n2)   /* (docs/45: the store's bytes from COLD.BIN straight into RAM) */
void gm_pg_fatal(uint32_t why, uint32_t a);
#define PG_FATAL(why, a) gm_pg_fatal(why, a)
#define PG_HRES ((int16_t *)0x25E20000)
#define PG_HRES_BITS 15
#endif
