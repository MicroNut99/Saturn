! pg_s.s - the paged code's entries (pg.c, R-Type Leo Saturn docs/35)
	.text
	.align	2
	.global	_pg_fault, _pg_find_fn, _gen_call, _gen_call_res
! a veneer's jump when its piece is not in RAM (or not marked used): r1 = the piece. Everything the caller has is
! kept (r2-r7, PR; r8-r14 are the C compiler's to keep; r0 and r1 are free at a function's entry); the registers and
! PR go on the stack before pg_load looks through it.
_pg_fault:
	sts.l	pr,@-r15
	mov.l	r2,@-r15
	mov.l	r3,@-r15
	mov.l	r4,@-r15
	mov.l	r5,@-r15
	mov.l	r6,@-r15
	mov.l	r7,@-r15
	sts.l	mach,@-r15
	sts.l	macl,@-r15
	mov	r1,r4
	mov.l	.load,r0
	jsr	@r0
	mov	r15,r5
	lds.l	@r15+,macl
	lds.l	@r15+,mach
	mov.l	@r15+,r7
	mov.l	@r15+,r6
	mov.l	@r15+,r5
	mov.l	@r15+,r4
	mov.l	@r15+,r3
	mov.l	@r15+,r2
	lds.l	@r15+,pr
	jmp	@r0
	nop
! from C: pg_find_fn(PS, IP) -> the function's entry (gen_find: r4 = IP, r3 = PS -> r1; uses r0-r2)
_pg_find_fn:
	sts.l	pr,@-r15
	mov	r4,r3
	mov.l	.find,r0
	jsr	@r0
	mov	r5,r4
	lds.l	@r15+,pr
	rts
	mov	r1,r0
! from C: a function's entry / a block to resume, as gen_enter and gen_enter_res take them (r1)
_gen_call:
	mov.l	.enter,r0
	jmp	@r0
	mov	r4,r1
_gen_call_res:
	mov.l	.enres,r0
	jmp	@r0
	mov	r4,r1
	.align	2
.load:	.long	_pg_load
.find:	.long	_gen_find
.enter:	.long	_gen_enter
.enres:	.long	_gen_enter_res
