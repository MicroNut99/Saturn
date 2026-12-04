/* m92m.h - R-Type Leo Saturn (docs/17): the M92 board around the V33, as the game build needs it. Plain C: the same
   code runs in the PC host (ghost.cpp) and on the Saturn.

   The game build runs the V33's program without counting its instructions, so the board's interrupts cannot come at
   MAME's moments. They come when the program waits for them: at its wait loop (3000:078C), while the main loop is a
   frame ahead (the word at E0032 is 2 or more). A frame's interrupts come in their screen order there: the raster
   interrupts (IR2, at the line the program wrote to port 9Eh less 128) still ahead of line 248, then the vblank
   interrupt (IR0, line 248). What the raster handlers write to the video ports is kept with their line, for the
   picture (the same as MAME drawing the lines above it with the registers before).

   The interrupt controller (a uPD71059, MAME's pic8259): the vector base from ICW2, the mask from OCW1. */
#ifndef M92M_H
#define M92M_H
#include <stdint.h>

#define M92M_SEGS 8
struct m92m_seg { int16_t y0; uint16_t ports[16]; };   /* the video ports (80h-9Fh, words) from line y0 on */
struct m92m {
	uint16_t pf[16];             /* the video ports now */
	int raster;                  /* the raster interrupt's line, -1: none */
	int line;                    /* where the frame is: the line of the last interrupt given (248: the vblank) */
	uint8_t pic_base, pic_mask, pic_icw;
	uint32_t frames;             /* vblank interrupts given */
	/* the frame being built for the picture: the ports at each raster interrupt */
	int nseg; struct m92m_seg seg[M92M_SEGS];
	int pending;                 /* the IR line chosen for the interrupt asked for (m92m_wait), -1: none */
	uint8_t sound_reply;         /* port 08h (the sound CPU's answer) */
	uint8_t sound_reads, sound_irq;   /* (the sound CPU as the game sees it: its first answer 00h, then 13h; command 20h, once
	                                     13h was read, answered 00h with IR3 - all MAME's whole run shows) */
};

void m92m_reset(struct m92m *m);
/* the program waits at its loop: 1 if an interrupt is to be taken now (the vector: m92m_vector) */
int m92m_wait(struct m92m *m);
/* the vector of the interrupt being taken (the controller's base + its line); the frame's bookkeeping moves on */
int m92m_vector(struct m92m *m);
/* the board's ports (I/O space): writes the program does, reads it does of ports the board answers itself (the
   rest - the pads and switches - are the host's) */
void m92m_out(struct m92m *m, uint32_t port, uint16_t data, uint16_t mask);
int m92m_in(struct m92m *m, uint32_t port, uint16_t *data);    /* 1: answered */
#endif
