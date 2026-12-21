SECTIONS { . = 0; .text : { *(.text.entry) *(.text*) *(.rodata*) } .data : { *(.data*) *(.bss*) *(COMMON) } /DISCARD/ : { *(.eh_frame) *(.comment) *(.note*) } }
