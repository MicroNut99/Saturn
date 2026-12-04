! sh_stubs.s - the bus functions as host calls (TRAPA #n) for the PC checker's SH-2 run (xcheck SH=1)
	.text
	.align 2
	.global _v33_wb_slow, _io_rw, _io_rb, _io_ww, _io_wb, _v33_fallback
_v33_wb_slow:	trapa #1
	rts
	nop
_io_rw:	trapa #2
	rts
	nop
_io_rb:	trapa #3
	rts
	nop
_io_ww:	trapa #4
	rts
	nop
_io_wb:	trapa #5
	rts
	nop
_v33_fallback:	trapa #6
	rts
	nop
	.global _v33_irq_vector, _v33_idle
_v33_irq_vector:	trapa #7
	rts
	nop
_v33_idle:	trapa #8
	rts
	nop
