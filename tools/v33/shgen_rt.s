! shgen_rt.s - the runtime of shgen.py's code (R-Type Leo Saturn, docs/12): entering it from C (gen_enter), calling C
! from it (gen_cwrap), the segment bases (gen_bases). In the generated code the V33's registers are AW CW DW BW SP BP
! IX = r8-r14, IY = r7; r6 = v33_mem, r5 = v33_mem + 0xE0000 (SS); GBR = &v33 (the state struct, v33state.h).
	.text
	.align	2
	.global	_gen_enter, _gen_enter_res, _gen_cwrap, _gen_bases

! from C: r1 = the generated code's entry. The C registers saved; the V33's loaded from the struct, stored back after.
_gen_enter:
	mov.l	r8,@-r15
	mov.l	r9,@-r15
	mov.l	r10,@-r15
	mov.l	r11,@-r15
	mov.l	r12,@-r15
	mov.l	r13,@-r15
	mov.l	r14,@-r15
	sts.l	pr,@-r15
	stc.l	gbr,@-r15
	mov.l	.v33,r0
	ldc	r0,gbr
	mov.l	@(0,r0),r8
	mov.l	@(4,r0),r9
	mov.l	@(8,r0),r10
	mov.l	@(12,r0),r11
	mov.l	@(16,r0),r12
	mov.l	@(20,r0),r13
	mov.l	@(24,r0),r14
	mov.l	@(28,r0),r7
	mov.l	r1,@-r15
	bsr	_gen_bases
	nop
	mov.l	@r15+,r1
	jsr	@r1
	nop
.leave:	mov.l	.v33,r1
	mov.l	r8,@(0,r1)
	mov.l	r9,@(4,r1)
	mov.l	r10,@(8,r1)
	mov.l	r11,@(12,r1)
	mov.l	r12,@(16,r1)
	mov.l	r13,@(20,r1)
	mov.l	r14,@(24,r1)
	mov.l	r7,@(28,r1)
	ldc.l	@r15+,gbr
	lds.l	@r15+,pr
	mov.l	@r15+,r14
	mov.l	@r15+,r13
	mov.l	@r15+,r12
	mov.l	@r15+,r11
	mov.l	@r15+,r10
	mov.l	@r15+,r9
	rts
	mov.l	@r15+,r8

! resuming (the dispatcher set v33_resume): r1 = a block's label inside a generated function. As gen_enter, but the
! block is entered through .shim, which pushes PR as the function's own entry does; v33_resume cleared.
_gen_enter_res:
	mov.l	r8,@-r15
	mov.l	r9,@-r15
	mov.l	r10,@-r15
	mov.l	r11,@-r15
	mov.l	r12,@-r15
	mov.l	r13,@-r15
	mov.l	r14,@-r15
	sts.l	pr,@-r15
	stc.l	gbr,@-r15
	mov.l	.v33,r0
	ldc	r0,gbr
	mov.l	@(0,r0),r8
	mov.l	@(4,r0),r9
	mov.l	@(8,r0),r10
	mov.l	@(12,r0),r11
	mov.l	@(16,r0),r12
	mov.l	@(20,r0),r13
	mov.l	@(24,r0),r14
	mov.l	@(28,r0),r7
	mov.l	r1,@-r15
	bsr	_gen_bases
	nop
	mov.l	@r15+,r1
	mov.l	.res,r2
	mov	#0,r0
	bsr	.shim
	mov.b	r0,@r2
	bra	.leave
	nop
.shim:	sts.l	pr,@-r15
	jmp	@r1
	nop

! from the generated code: r2 = a C function (void f(void)); the registers to the struct, the call, back;
! returns as a generated function does (T = v33_unwind, r0 = IP)
_gen_cwrap:
	sts.l	pr,@-r15
	mov.l	.v33,r1
	mov.l	r8,@(0,r1)
	mov.l	r9,@(4,r1)
	mov.l	r10,@(8,r1)
	mov.l	r11,@(12,r1)
	mov.l	r12,@(16,r1)
	mov.l	r13,@(20,r1)
	mov.l	r14,@(24,r1)
	jsr	@r2
	mov.l	r7,@(28,r1)
	mov.l	.v33,r1
	mov.l	@(0,r1),r8
	mov.l	@(4,r1),r9
	mov.l	@(8,r1),r10
	mov.l	@(12,r1),r11
	mov.l	@(16,r1),r12
	mov.l	@(20,r1),r13
	mov.l	@(24,r1),r14
	bsr	_gen_bases
	mov.l	@(28,r1),r7
	mov.l	.unw,r1			! (as a generated function returns: T = unwinding, r0 = IP)
	mov.b	@r1,r0
	cmp/pl	r0
	mov.w	@(48,gbr),r0
	extu.w	r0,r0
	lds.l	@r15+,pr
	rts
	nop

! sb[i] = (s[i] << 4) - 0xE0000 (DS1, PS, SS, DS0): with r5 = v33_mem + 0xE0000 the base of an address r0 = sb[i] +
! offset; r6 = v33_mem + (DS0 << 4), DS0's own base. Uses r0, r1.
_gen_bases:
	mov.l	.m0e,r1
	mov.l	@(32,gbr),r0
	shll2	r0
	shll2	r0
	add	r1,r0
	mov.l	r0,@(84,gbr)
	mov.l	@(36,gbr),r0
	shll2	r0
	shll2	r0
	add	r1,r0
	mov.l	r0,@(88,gbr)
	mov.l	@(40,gbr),r0
	shll2	r0
	shll2	r0
	add	r1,r0
	mov.l	r0,@(92,gbr)
	mov.l	@(44,gbr),r0
	shll2	r0
	shll2	r0
	mov.l	.mem,r6
	add	r0,r6
	add	r1,r0
	mov.l	r0,@(96,gbr)
	mov.l	.memss,r5
	rts
	nop
	.align	2
.v33:	.long	_v33
.unw:	.long	_v33_unwind
.res:	.long	_v33_resume
.mem:	.long	_v33_mem
.memss:	.long	_v33_mem+0xe0000
.m0e:	.long	-0xe0000
