! shgen_rt.s - the runtime of shgen.py's code (R-Type Leo Saturn, docs/12): entering it from C (gen_enter), calling C
! from it (gen_cwrap), the segment bases (gen_bases). In the generated code the V33's registers are AW CW DW BW SP BP
! IX = r8-r14, IY = r7; r6 = v33_mem, r5 = v33_mem + 0xE0000 (SS); GBR = &v33 (the state struct, v33state.h).
	.text
	.align	2
	.global	_gen_enter, _gen_enter_res, _gen_cwrap, _gen_bases, _gen_sbase, _gen_psw, _gen_setpsw, _gen_find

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

! the segment bases: sb[i] (DS1, PS, SS, DS0) with r5 = _gen_ssb (page E: v33_mem + 0xE0000, or with V33_EPAGE its
! array in RAM-H, v33_e) the base of an address r0 = sb[i] + offset; r6 = DS0's own base. Uses r0, r1.
_gen_bases:
	mov.l	r2,@-r15
	mov.l	.ke0000,r2
	mov.l	.sbk,r1
	mov.l	@(32,gbr),r0
	shll2	r0
	shll2	r0
	cmp/eq	r2,r0
	bf/s	.gb0
	add	r1,r0
	mov	#0,r0
.gb0:	mov.l	r0,@(84,gbr)
	mov.l	@(36,gbr),r0
	shll2	r0
	shll2	r0
	cmp/eq	r2,r0
	bf/s	.gb1
	add	r1,r0
	mov	#0,r0
.gb1:	mov.l	r0,@(88,gbr)
	mov.l	@(40,gbr),r0
	shll2	r0
	shll2	r0
	cmp/eq	r2,r0
	bf/s	.gb2
	add	r1,r0
	mov	#0,r0
.gb2:	mov.l	r0,@(92,gbr)
	mov.l	@(44,gbr),r0
	shll2	r0
	shll2	r0
	cmp/eq	r2,r0
	bf/s	.gb3
	add	r1,r0
	mov	#0,r0
.gb3:	mov.l	r0,@(96,gbr)
	mov.l	.memss,r5
	mov	r5,r6
	add	r0,r6
	rts
	mov.l	@r15+,r2
! a segment's bases: r0 = its value << 2 (shifted twice more here) -> r1 = its own base (v33_mem + s << 4, or page E's
! array for 0xE000 - a segment that only overlaps page E is not seen in the game: docs/12), r0 = sb = r1 - _gen_ssb
_gen_sbase:
	shll2	r0
	mov.l	.ke0000,r1
	cmp/eq	r1,r0
	bt	.sbe
	mov.l	.mem,r1
	add	r0,r1
	mov.l	.memss,r0
	neg	r0,r0
	rts
	add	r1,r0
.sbe:	mov.l	.memss,r1
	rts
	mov	#0,r0
! a generated function by PS:IP (an indirect call): r4 = IP, r3 = PS -> r1 = its A_ entry, or 0. Uses r0-r2.
! (shgen.py's table _gen_ftab: 2048 slots + 64 spare, the hash (IP >> 1) ^ (PS >> 8), the empty key 0xFFFFFFFF)
_gen_find:
	mov	r3,r2
	shll16	r2
	or	r4,r2
	mov	r3,r1
	shlr8	r1
	mov	r4,r0
	shlr	r0
	xor	r1,r0
	mov.w	.hmask,r1
	and	r1,r0
	shll2	r0
	shll	r0
	mov.l	.ftab,r1
	add	r0,r1
.fl:	mov.l	@r1,r0
	cmp/eq	r0,r2
	bt	.ff
	cmp/eq	#-1,r0
	bt	.fn
	bra	.fl
	add	#8,r1
.ff:	rts
	mov.l	@(4,r1),r1
.fn:	rts
	mov	#0,r1

! PUSHF's word from the struct's flags (MAME's CompressFlags): r0. Uses r0-r3.
_gen_psw:
	mov.l	@(68,gbr),r0		! C
	cmp/pl	r0
	movt	r1
	mov	#2,r0
	or	r0,r1
	mov.l	@(72,gbr),r0		! P: parity[ParityVal & 0xff]
	extu.b	r0,r0
	mov.l	.par,r2
	mov.b	@(r0,r2),r0
	shll2	r0
	or	r0,r1
	mov.l	@(56,gbr),r0		! A
	tst	r0,r0
	movt	r0
	xor	#1,r0
	shll2	r0
	shll2	r0
	or	r0,r1
	mov.l	@(64,gbr),r0		! Z: ZeroVal == 0
	tst	r0,r0
	movt	r0
	shll2	r0
	shll2	r0
	shll2	r0
	or	r0,r1
	mov.l	@(52,gbr),r0		! S: SignVal < 0
	shll	r0
	movt	r0
	shll8	r0
	shlr	r0
	or	r0,r1
	mov.b	@(76,gbr),r0		! TF
	extu.b	r0,r0
	shll8	r0
	or	r0,r1
	mov.b	@(77,gbr),r0		! IF
	extu.b	r0,r0
	shll8	r0
	shll	r0
	or	r0,r1
	mov.b	@(78,gbr),r0		! DF
	extu.b	r0,r0
	shll8	r0
	shll2	r0
	or	r0,r1
	mov.l	@(60,gbr),r0		! O
	tst	r0,r0
	movt	r0
	xor	#1,r0
	shll8	r0
	shll2	r0
	shll	r0
	or	r0,r1
	mov.b	@(79,gbr),r0		! MF
	extu.b	r0,r0
	shll8	r0
	shll8	r0
	shlr	r0
	or	r0,r1
	mov.w	.k7000,r0
	or	r1,r0
	rts
	extu.w	r0,r0

! POPF (MAME's ExpandFlags): r4 = the word into the struct's flags; MF = 1. Uses r0-r3.
_gen_setpsw:
	mov	r4,r0
	and	#1,r0
	mov.l	r0,@(68,gbr)		! CarryVal
	mov	r4,r0
	shlr2	r0
	and	#1,r0
	xor	#1,r0
	mov.l	r0,@(72,gbr)		! ParityVal = !(f & 4)
	mov	r4,r0
	and	#0x10,r0
	mov.l	r0,@(56,gbr)		! AuxVal
	mov	r4,r0
	and	#0x40,r0
	tst	r0,r0
	movt	r0
	mov.l	r0,@(64,gbr)		! ZeroVal = !(f & 0x40)
	mov	r4,r0
	shll16	r0
	shll8	r0
	shll	r0
	subc	r0,r0
	mov.l	r0,@(52,gbr)		! SignVal = (f & 0x80) ? -1 : 0
	mov	r4,r0
	shlr8	r0
	and	#1,r0
	mov.b	r0,@(76,gbr)		! TF
	mov	r4,r0
	shlr8	r0
	shlr	r0
	and	#1,r0
	mov.b	r0,@(77,gbr)		! IF
	mov	r4,r0
	shlr8	r0
	shlr2	r0
	and	#1,r0
	mov.b	r0,@(78,gbr)		! DF
	mov.w	.k800,r0
	and	r4,r0
	mov.l	r0,@(60,gbr)		! OverVal
	mov	#1,r0
	rts
	mov.b	r0,@(79,gbr)		! MF

	.align	2
.v33:	.long	_v33
.unw:	.long	_v33_unwind
.res:	.long	_v33_resume
.par:	.long	_v33_parity
.ftab:	.long	_gen_ftab
.hmask:	.word	0x07ff
	.align	2
.k7000:	.word	0x7000
.k800:	.word	0x0800
	.align	2
.mem:	.long	_v33_mem
.memss:	.long	_gen_ssb
.ke0000:	.long	0xe0000
.sbk:	.long	_gen_sbk
