! sh_stubs.s - the bus functions as host calls (TRAPA #n) for the PC checker's SH-2 run (xcheck SH=1)
! (each TRAPA at 4n+2, so the RTS after it is at 4n: Ymir's SH-2 refills its fetch there when the host jumps to it)
	.text
	.global _io_rw, _io_rb, _io_ww, _io_wb, _v33_fallback, _v33_irq_vector, _v33_idle
	.align 2
	nop
_io_rw:	trapa #2
	rts
	nop
	.align 2
	nop
_io_rb:	trapa #3
	rts
	nop
	.align 2
	nop
_io_ww:	trapa #4
	rts
	nop
	.align 2
	nop
_io_wb:	trapa #5
	rts
	nop
	.align 2
	nop
_v33_fallback:	trapa #6
	rts
	nop
	.align 2
	nop
_v33_irq_vector:	trapa #7
	rts
	nop
	.align 2
	nop
_v33_idle:	trapa #8
	rts
	nop
