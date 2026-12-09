/* the reader's first instruction at 0x00280000: a stack in the IP's place, then reader() */
__asm__(".section .text.start\n.global _rstart\n_rstart:\n mov.l 1f,r15\n mov.l 2f,r0\n jmp @r0\n nop\n.align 2\n1: .long 0x06003FF0\n2: .long _reader\n");
