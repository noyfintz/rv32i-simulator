/*
 * Flat layout from address 0: _start first, so entry PC == load address == 0.
 * The stack grows down from the top of simulator memory; tests check that it
 * stays above PROGRAM_REGION_END.
 */
ENTRY(_start)

PROGRAM_REGION_END = 0x10000;

SECTIONS
{
    . = 0;
    .text   : { *(.text.start) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.* .srodata .srodata.*) }
    .data   : { *(.data .data.* .sdata .sdata.*) }
    .bss    : { *(.bss .bss.* .sbss .sbss.* COMMON) }
    _end = .;

    /DISCARD/ : { *(.comment) *(.note .note.*) *(.eh_frame*) }
}

ASSERT(_end <= PROGRAM_REGION_END, "program image and .bss exceed PROGRAM_REGION_END")
