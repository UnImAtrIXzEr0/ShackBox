/* APP.BIN: everything in RAM from 0x20100000, the exception vectors first
 * (src/rtos/start.S): they are the entry point, and VBAR wants them 32-byte
 * aligned. */
ENTRY(_start)
/* LOW: the RAM under the program, unused while it runs (board.h: the boot
 * stages use it before; only the console's "load" writes there after). Not
 * cleared at start: for buffers filled before they are read (.lowram). */
MEMORY { RAM (rwx) : ORIGIN = 0x20100000, LENGTH = 6M
         LOW (rw)  : ORIGIN = 0x20010200, LENGTH = 0x20100000 - 0x20010200 }
SECTIONS {
    __image_start = ORIGIN(RAM);
    .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) . = ALIGN(4); } > RAM
    .data : { *(.data*) . = ALIGN(4); } > RAM
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    .lowram (NOLOAD) : { *(.lowram*) } > LOW
    /DISCARD/ : { *(.ARM.exidx*) *(.comment) }
}
