/* m92m.c - the M92 board around the V33 for the game build (m92m.h, docs/17). */
#include "m92m.h"

static int ord(int line) { return (line - 249) & 255; }   /* a frame's lines in screen order from the vblank: 249 .. 247, 248 last */

static int armed;
void m92m_reset(struct m92m *m)
{
	armed = 0;
	unsigned char *p = (unsigned char *)m;
	for (unsigned i = 0; i < sizeof *m; i++) p[i] = 0;
	m->raster = -1; m->line = -1; m->pending = -1;
	m->pic_mask = 0xff;
}

/* the raster interrupt is due again once the program has written its line (MAME: the write clears IR2, so the next
   match is a new edge) */
int m92m_wait(struct m92m *m)
{
	if (m->pending >= 0) return 1;
	if (m->sound_irq && !(m->pic_mask & 8)) { m->pending = 3; return 1; }   /* (the sound CPU answers at once) */
	if (m->raster >= 0 && m->raster != 248 && armed && !(m->pic_mask & 4) && (m->line < 0 || ord(m->raster) > ord(m->line)))
		m->pending = 2;
	else if (!(m->pic_mask & 1)) m->pending = 0;
	else return 0;
	return 1;
}

int m92m_vector(struct m92m *m)
{
	int ir = m->pending; m->pending = -1;
	if (ir == 2) {
		armed = 0; m->line = m->raster;
		if (m->nseg < M92M_SEGS) { struct m92m_seg *s = &m->seg[m->nseg++]; s->y0 = (int16_t)m->raster; for (int i = 0; i < 16; i++) s->ports[i] = m->pf[i]; }
	} else if (ir == 3) {
		m->sound_irq = 0;
	} else if (ir == 0) {
		m->line = -1; m->frames++;
		m->nseg = 1; m->seg[0].y0 = 0; for (int i = 0; i < 16; i++) m->seg[0].ports[i] = m->pf[i];
	}
	return m->pic_base + ir;
}

void m92m_out(struct m92m *m, uint32_t port, uint16_t data, uint16_t mask)
{
	port &= 0xfe;
	if (port >= 0x80 && port < 0xa0) {
		int i = (port - 0x80) >> 1;
		m->pf[i] = (uint16_t)((m->pf[i] & ~mask) | (data & mask));
		if (i == 15) { m->raster = (m->pf[15] - 128) & 0xffff; if (m->raster > 255) m->raster = -1; armed = 1; }
		/* (the writes inside a frame go to its newest part: the picture's lines from that interrupt on) */
		if (m->nseg > 0) m->seg[m->nseg - 1].ports[i] = m->pf[i];
		return;
	}
	if (port == 0x00 && (mask & 0xff)) {          /* the sound latch: command 20h is answered */
		if ((data & 0xff) == 0x20 && m->sound_reads >= 2) { m->sound_reply ^= 0x13; m->sound_irq = 1; }   /* (once it has said 13h: 00h, 13h, 00h ... in turn, one an 0x20 - MAME's whole run) */
		return;
	}
	if (port == 0x40 && (mask & 0xff)) {          /* ICW1 (bit 4) or an OCW2/3 */
		if (data & 0x10) m->pic_icw = (uint8_t)(0x80 | (data & 3));   /* (waiting for ICW2; bit 1 SNGL: no ICW3, bit 0: an ICW4) */
		return;
	}
	if (port == 0x42 && (mask & 0xff)) {          /* ICW2-4 after an ICW1, else OCW1 (the mask) */
		uint8_t d = (uint8_t)data;
		if (m->pic_icw & 0x80) { m->pic_base = d & 0xf8; m->pic_icw = (uint8_t)((m->pic_icw & 2 ? 0 : 0x10) | (m->pic_icw & 1 ? 0x20 : 0)); return; }
		if (m->pic_icw & 0x10) { m->pic_icw &= 0x20; return; }          /* (ICW3) */
		if (m->pic_icw & 0x20) { m->pic_icw = 0; return; }              /* (ICW4) */
		m->pic_mask = d;
		return;
	}
}

int m92m_in(struct m92m *m, uint32_t port, uint16_t *data)
{
	port &= 0xfe;
	if (port == 0x08) {
		if (m->sound_reads < 2 && ++m->sound_reads == 2) m->sound_reply = 0x13;   /* (its first answer 00h, then 13h) */
		*data = m->sound_reads == 1 ? 0 : m->sound_reply;
		return 1;
	}
	return 0;
}
