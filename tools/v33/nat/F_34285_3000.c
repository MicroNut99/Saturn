/* F_34285_3000 by hand (docs/11): the sprite list builder at 3000:4285. It copies an object's pieces (DS0:IY, 8 bytes
   each, ended by 0x8000 in the second word) into the sprite list (DS1:IX, 8 bytes a sprite, two for a piece whose
   flag 8 is set), counting the sprites in SS:[0044], in one of four orientations (AW bits 0x40 and 0x20).
   Registers and memory end as the translation leaves them; the flags are dead at its returns. Included by the
   generated C after F_34285_3000_x, the translation, which takes over at an interrupt point or the window's end. */
#ifndef NAT_34285
#define NAT_34285
static void F_34285_3000_x(void);
#ifndef NAT_NREG
#define NAT_NREG
struct nreg { uint32_t aw, cw, dw, bw, sp, bp, ix, iy, ip; };   /* (the registers a hand-written function keeps, nat/) */
static inline void nreg_in(struct nreg *r) { r->aw = m_w[AW]; r->cw = m_w[CW]; r->dw = m_w[DW]; r->bw = m_w[BW];
	r->sp = m_w[SP]; r->bp = m_w[BP]; r->ix = m_w[IX]; r->iy = m_w[IY]; }
static inline void nreg_out(const struct nreg *r) { m_w[AW] = r->aw; m_w[CW] = r->cw; m_w[DW] = r->dw; m_w[BW] = r->bw;
	m_w[SP] = r->sp; m_w[BP] = r->bp; m_w[IX] = r->ix; m_w[IY] = r->iy; }
#endif
/* the body, on registers in *r: 0 when it returned (r->ip the return address, popped), else the IP to hand over at
   (the registers in *r as the V33 has them there) */
static inline __attribute__((always_inline)) uint32_t n34285(struct nreg *r)
{
	uint32_t aw = r->aw, cw = r->cw, dw = r->dw, bw = r->bw, ix = r->ix, iy = r->iy;
	uint32_t ds0, ds1 = (uint32_t)m_s[DS1] << 4, ip;
	const uint32_t bp = r->bp;
#define NAT_OUT() do { r->aw = aw; r->cw = cw; r->dw = dw; r->bw = bw; r->ix = ix; r->iy = iy; } while (0)
#define NAT_HAND(at) do { NAT_OUT(); return (at); } while (0)
#define RD0(o) rw(ds0 + (uint16_t)(iy + (o)))
#define RB0(o) rb(ds0 + (uint16_t)(iy + (o)))
#define WR1(o, v) ww(ds1 + (uint16_t)(ix + (o)), (uint16_t)(v))
#define AH_SET(v) (aw = (aw & 0x00ff) | ((uint32_t)(uint8_t)(v) << 8))
#define AL_SET(v) (aw = (aw & 0xff00) | (uint8_t)(v))
#define DH_SET(v) (dw = (dw & 0x00ff) | ((uint32_t)(uint8_t)(v) << 8))
#define COUNT44() do { uint32_t a_ = V33_SSB + 0x44; ww(a_, (uint16_t)(rw(a_) + 1)); } while (0)
	if (NAT_BUSY(64)) NAT_HAND(0x4285);
	/* 4285-42ad */
	{
		uint32_t a = V33_SSB + (uint16_t)(bp + 44); uint8_t b = rb(a);
		NAT_COUNT(2);
		if (b) {
			b = (uint8_t)(b - 1); wb(a, b); NAT_COUNT(2);
			if (!b) { dw = (dw & 0xff00) | rb(V33_SSB + (uint16_t)(bp + 52)); NAT_COUNT(1); }
		}
	}
	AH_SET(rb(V33_SSB + (uint16_t)(bp + 13)) & 0x80);
	dw = (dw & 0xff00) | (uint8_t)(dw | (aw >> 8));
	iy = rw(((uint32_t)m_s[DS0] << 4) + iy);
	cw = (uint16_t)(cw + 0x60);
	bw = (uint16_t)(0x178 - bw);
	AH_SET(0);
	NAT_COUNT(10);
	int v = (aw & 0x40) ? ((aw & 0x20) ? 3 : 1) : ((aw & 0x20) ? 2 : 0);
	NAT_COUNT(v == 0 ? 2 : v == 1 ? 1 + 2 : v == 2 ? 2 + 1 + 2 : 1 + 2 + 1);
	/* the set-up: 42b8 / 432e / 43bc / 443e (the same in all four); the jump out of the function (IX past the list's
	   first word) is left to the translation, from the set-up's start */
	{
		static const uint16_t at[4] = { 0x42b8, 0x432e, 0x43bc, 0x443e };
		uint32_t d0 = (uint16_t)((iy >> 2) + 0x4000) << 4, y0 = (iy << 2) & 0x0f;
		if (ix > rw(d0 + y0)) NAT_HAND(at[v]);
		aw = d0 >> 4; ds0 = d0; iy = y0;
		NAT_COUNT(10);
	}
	m_s[DS0] = (uint16_t)(ds0 >> 4);
	static const uint16_t head[4] = { 0x42d2, 0x4348, 0x43d6, 0x4458 };
	for (;;) {
		if (NAT_BUSY(32)) NAT_HAND(head[v]);
		uint32_t t2 = RD0(2);
		NAT_COUNT(2);
		if (t2 == 0x8000) break;
		uint32_t dh;
		switch (v) {
		case 0:   /* 42d9 */
			aw = (t2 + cw) & 0x1ff; WR1(6, aw);
			aw = RD0(6); WR1(2, aw);
			AH_SET(RB0(8)); AL_SET(dw); WR1(4, aw);
			aw = (uint16_t)(bw - RD0(4)) & 0x1ff;
			AH_SET((aw >> 8) | RB0(9));
			dh = rb(V33_SSB + 0x8ef8); DH_SET(dh);
			AH_SET((aw >> 8) | dh);
			WR1(0, aw);
			NAT_COUNT(14 + 6);
			break;
		case 1:   /* 434f */
			aw = (t2 + cw) & 0x1ff; WR1(6, aw);
			aw = RD0(6); WR1(2, aw);
			AH_SET(RB0(8)); AL_SET(dw); aw ^= 0x200; WR1(4, aw);
			aw = 0xfff0;
			dh = rb(V33_SSB + 0x8ef8) | RB0(9); DH_SET(dh);
			NAT_COUNT(15 + 2 + 9);
			if (dw & 0x200) { aw = (uint16_t)(aw << 1); NAT_COUNT(1); }
			if (dw & 0x400) { aw = (uint16_t)(aw << 2); NAT_COUNT(2); }
			aw = (uint16_t)(aw + bw + RD0(4)) & 0x1ff;
			AH_SET((aw >> 8) | dh);
			WR1(0, aw);
			break;
		case 2:   /* 43dd */
			aw = (uint16_t)(cw - t2) & 0x1ff; WR1(6, aw);
			dh = rb(V33_SSB + 0x8ef8) | RB0(9); DH_SET(dh);
			aw = 0x10;
			NAT_COUNT(10 + 3 + 9 + 4);
			if (dw & 0x800) { aw = 0x20; NAT_COUNT(1); }
			{ uint32_t a = ds1 + (uint16_t)(ix + 6); ww(a, (uint16_t)(rw(a) - aw)); }
			aw = RD0(6); WR1(2, aw);
			AH_SET(RB0(8)); AL_SET(dw); aw ^= 0x100; WR1(4, aw);
			aw = (uint16_t)(bw - RD0(4)) & 0x1ff;
			AH_SET((aw >> 8) | dh);
			WR1(0, aw);
			break;
		default:  /* 445f */
			aw = (uint16_t)(cw - t2) & 0x1ff; WR1(6, aw);
			dh = rb(V33_SSB + 0x8ef8) | RB0(9); DH_SET(dh);
			aw = 0x10;
			NAT_COUNT(10 + 10);
			if (dw & 0x800) { aw = 0x20; NAT_COUNT(1); }
			{ uint32_t a = ds1 + (uint16_t)(ix + 6); ww(a, (uint16_t)(rw(a) - aw)); }
			aw = RD0(6); WR1(2, aw);
			AH_SET(RB0(8)); AL_SET(dw); aw ^= 0x300; WR1(4, aw);
			aw = 0xfff0;
			if (dw & 0x200) { aw = (uint16_t)(aw << 1); NAT_COUNT(1); }
			if (dw & 0x400) NAT_HAND(0x44a2);   /* (44a2 jumps out of the function: the translation from there) */
			NAT_COUNT(2 + 9);
			aw = (uint16_t)(aw + bw + RD0(4)) & 0x1ff;
			AH_SET((aw >> 8) | dh);
			WR1(0, aw);
			break;
		}
		ix = (uint16_t)(ix + 8); COUNT44();
		if (RB0(9) & 8) { ix = (uint16_t)(ix + 8); COUNT44(); NAT_COUNT(2); }
		iy = (uint16_t)(iy + 8);
		NAT_COUNT(2);
	}
	NAT_COUNT(1);
	/* the return (RET): IP from the stack */
	r->sp = (uint16_t)(r->sp + 2);
	ip = rw(V33_SSB + (uint16_t)(r->sp - 2));
	NAT_OUT();
	r->ip = ip;
	return 0;
#undef NAT_OUT
#undef NAT_HAND
#undef RD0
#undef RB0
#undef WR1
#undef AH_SET
#undef AL_SET
#undef DH_SET
#undef COUNT44
}
static void F_34285_3000(void)
{
	if (v33_resume) { F_34285_3000_x(); return; }
	struct nreg r; nreg_in(&r);
	uint32_t h = n34285(&r);
	nreg_out(&r);
	if (h) { m_ip = h; v33_resume = 1; F_34285_3000_x(); return; }
	m_ip = r.ip;
}
#endif
