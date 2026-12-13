/* the flashed firmware: uboot jumps to _start at 0x1e00120, the app.bin in the flash (mapped by the sfc).
   app.bin is .text + .data + .data_code back to back (tools/ac636n-elf2app.py, the asserts at the bottom),
   the start-up copies .data and .data_code (ram code) to ram.
   ram (the sdk's sdk_ld.c): 0x10000 up to the result block and the kept record, then the rom's area
   (update area 0x31ae0, the rom's os state 0x31b60-, its interrupt nesting counter 0x31c84, the vector
   table 0x31f00-0x32000). */
ENTRY(_start)

#include "rom.ld"

MEMORY {
    flash(rx) : ORIGIN = 0x1e00120, LENGTH = 0x3c000 - 0x1120
    ram(rwx) : ORIGIN = 0x10000, LENGTH = 0x31000 - 0x10000
    result(rw) : ORIGIN = 0x31000, LENGTH = 0xac0
    boot_keep(rw) : ORIGIN = 0x31ac0, LENGTH = 0x20
}

SECTIONS {
    .text : {
        KEEP(*(.text.start))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > flash

    .data : ALIGN(4) {
        *(.data*)
        *(.sdata*)
        . = ALIGN(4);
    } > ram AT > flash

    /* ram code (gnu::section(".ram_code"), the functions must also be noinline) */
    .data_code : ALIGN(4) {
        *(.ram_code*)
        . = ALIGN(4);
    } > ram AT > flash

    .bss (NOLOAD) : ALIGN(4) {
        *(.bss*)
        *(.sbss*)
        *(COMMON)
        . = ALIGN(4);
    } > ram

    /* the main stack (sp) and the interrupt stack (ssp), outside bss (the start-up clears bss on them) */
    .stack (NOLOAD) : ALIGN(8) {
        . += 0x1000;
    } > ram
    stack_top = ADDR(.stack) + SIZEOF(.stack);
    .irq_stack (NOLOAD) : ALIGN(8) {
        . += 0x800;
    } > ram
    irq_stack_top = ADDR(.irq_stack) + SIZEOF(.irq_stack);

    heap_start = ALIGN(8);
    heap_end = ORIGIN(ram) + LENGTH(ram);

    /* the log of the last boot (result.hpp), kept across resets */
    .ram_result (NOLOAD) : {
        KEEP(*(.ram_result))
        /* the record of a cpu exception (startup-flash.cpp) */
        . = ALIGN(4);
        KEEP(*(.crash_record))
    } > result

    /* boot::Keep (boot.cpp), kept across resets */
    .boot_keep (NOLOAD) : {
        KEEP(*(.boot_keep))
    } > boot_keep

    data_start = ADDR(.data);
    data_end = data_start + SIZEOF(.data);
    data_load = LOADADDR(.data);
    ram_code_start = ADDR(.data_code);
    ram_code_end = ram_code_start + SIZEOF(.data_code);
    ram_code_load = LOADADDR(.data_code);
    bss_start = ADDR(.bss);
    bss_end = bss_start + SIZEOF(.bss);

    /* no constructors are run, globals must be constant-initialized */
    ASSERT(SIZEOF(.init_array) == 0, "dynamic initialization of globals is not supported")
    ASSERT(_start == ORIGIN(flash), "_start must be first in .text, uboot jumps there")
    ASSERT(data_load == ADDR(.text) + SIZEOF(.text), ".data must follow .text in the image")
    ASSERT(ram_code_load == data_load + SIZEOF(.data), ".data_code must follow .data in the image")
}
