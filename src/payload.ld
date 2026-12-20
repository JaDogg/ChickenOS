OUTPUT_FORMAT("elf32-tic6x-le")
OUTPUT_ARCH(tic6x)
ENTRY(_start)
MEMORY {
    CODE (rwx) : ORIGIN = 0xC3F00000, LENGTH = 0x80000
    RAM  (rwx) : ORIGIN = 0xC3F80000, LENGTH = 0x20000
    SMF  (rwx) : ORIGIN = 0xC3FA0000, LENGTH = 0x10000
}
SECTIONS {
    .text : {
        *(.text._start)
        *(.text .text.*)
    } > CODE
    .rodata : { *(.rodata .rodata.* .const .const.* .switch .switch.*) } > CODE
    .data : { *(.data .data.*) } > CODE
    .fardata : { *(.fardata .fardata.*) } > CODE
    .bigdata : { *(.bigdata .bigdata.*) } > RAM
    .wvdata (NOLOAD) : { *(.wvdata .wvdata.*) } > RAM
    .smfdata (NOLOAD) : { *(.smfdata .smfdata.*) } > SMF
    /* plain statics: garbage on hardware until ensure_init() zeroes them */
    .far (NOLOAD) : {
        __far_start = .;
        *(.far .far.*) *(.bss .bss.*) *(COMMON)
        __far_end = .;
    } > SMF
    /DISCARD/ : { *(.c6xabi.attributes) *(.c6xabi.exidx*) *(.c6xabi.extab*)
                  *(.comment) *(.note*) *(.debug*) *(.TI.*) *(__TI_*) }
}
