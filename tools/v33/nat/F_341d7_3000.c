/* F_341d7_3000 by hand (docs/11): the caller of the sprite list builder (3000:41d7). For each of the lists SS:[2650]
   up to SS:[263E] (BP, 4 apart), it walks the objects linked through [BP+20] while BP > 0x2650 and calls 3000:4285
   (nat/F_34285_3000.c, inlined here) for each with DS0 0x1000, CW/BW from [BP+22]/[BP+24] (bytes swapped, rotated
   left twice), IY [BP+16], AW [BP+12], DL [BP+15]. An interrupt point or a jump out hands over to the translations
   (F_341d7_3000_x, F_34285_3000_x), which go on exactly. Needs F_34285_3000 in the --native list too. */
#include "F_34285_3000.c"
static uint16_t nat_rol2(uint32_t v) { v &= 0xffff; return (uint16_t)((v << 2) | (v >> 14)); }
static void F_341d7_3000(void)
{
	if (v33_resume) { F_341d7_3000_x(); return; }
	struct nreg r; nreg_in(&r);
#define NAT_HAND(at) do { nreg_out(&r); m_ip = (at); v33_resume = 1; F_341d7_3000_x(); return; } while (0)
	for (;;) {
		/* 41d7: the function's start and its outer loop's head (an interrupt point) */
		if (NAT_BUSY(64)) NAT_HAND(0x41d7);
		r.sp = (uint16_t)(r.sp - 2); ww(V33_SSB + r.sp, (uint16_t)r.bp);
		r.bp = rw(V33_SSB + (uint16_t)(r.bp + 20));
		NAT_COUNT(4);
		while (r.bp > 0x2650) {
			r.aw = 0x1000; m_s[DS0] = 0x1000;
			r.cw = rw(V33_SSB + (uint16_t)(r.bp + 22));
			r.bw = rw(V33_SSB + (uint16_t)(r.bp + 24));
			r.bw = nat_rol2((r.bw >> 8) | ((r.bw & 0xff) << 8));
			r.cw = nat_rol2((r.cw >> 8) | ((r.cw & 0xff) << 8));
			r.iy = rw(V33_SSB + (uint16_t)(r.bp + 16));
			r.aw = rw(V33_SSB + (uint16_t)(r.bp + 12));
			r.dw = (r.dw & 0xff00) | rb(V33_SSB + (uint16_t)(r.bp + 15));
			r.sp = (uint16_t)(r.sp - 2); ww(V33_SSB + r.sp, 0x4204);   /* (CALL 4285) */
			NAT_COUNT(1 + 11 + 2);
			uint32_t h = n34285(&r);
			if (h) {    /* the builder handed over: its translation, then this one's from the return */
				nreg_out(&r); m_ip = h; v33_resume = 1; F_34285_3000_x();
				if (v33_unwind) return;
				if (m_s[PS] != 0x3000 || m_ip != 0x4204) { v33_unwind = 1; return; }
				v33_resume = 1; F_341d7_3000_x(); return;
			}
			if (r.ip != 0x4204) { nreg_out(&r); m_ip = r.ip; v33_unwind = 1; return; }
			r.bp = rw(V33_SSB + (uint16_t)(r.bp + 20));
			NAT_COUNT(3);
		}
		/* 420d */
		r.sp = (uint16_t)(r.sp + 2); r.bp = rw(V33_SSB + (uint16_t)(r.sp - 2));
		r.bp = (uint16_t)(r.bp + 4);
		NAT_COUNT(4);
		if (r.bp >= 0x263e) break;
	}
	NAT_COUNT(1);
	r.sp = (uint16_t)(r.sp + 2);
	m_ip = rw(V33_SSB + (uint16_t)(r.sp - 2));
	nreg_out(&r);
#undef NAT_HAND
}
