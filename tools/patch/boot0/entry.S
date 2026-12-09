/* entry.S - the first read file's first bytes (docs/54): at 0x06004000, where the BIOS or a loader puts the first file.
   Masks interrupts, copies the rest of the file (the reader, linked at 0x00280000) to the low work RAM, purges the
   cache and jumps there. Only PC-relative addressing: it runs where it is loaded. */
        .section .text
        .align  2
        .global _entry
_entry:
        mov     #0xF0, r0
        extu.b  r0, r0
        ldc     r0, sr
        mova    img, r0
        mov     r0, r1
        mov.l   size, r3
        mov.l   dest, r2
1:      mov.l   @r1+, r0
        mov.l   r0, @r2
        dt      r3
        bf/s    1b
        add     #4, r2
        mov.l   ccr, r1
        mov     #0x10, r0
        mov.b   r0, @r1
        mov     #0x01, r0
        mov.b   r0, @r1
        mov.l   dest, r0
        jmp     @r0
        nop
        .align  2
size:   .long   0x51E51E51          /* (longs of the reader: patched by mk_boot0.py) */
dest:   .long   0x00280000
ccr:    .long   0xFFFFFE92
        .align  4
img:
