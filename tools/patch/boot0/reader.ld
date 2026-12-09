SECTIONS { . = 0x00280000; .text : { *(.text.start) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } .bss : { *(.bss*) *(COMMON) . = ALIGN(4); } }
