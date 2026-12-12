/* ram image, run by the mask rom's download mode (usb msd "UBOOT1.00"): the host writes the loadable
   sections with scsi FB 06 and calls ram_entry with FB 08 on the rom's stack (~1 KiB).
   the rom uses 0x10880-0x115xx and 0x31bxx-0x31fff in this mode. */
ENTRY(ram_entry)

#include "rom.ld"

MEMORY {
    ram(rwx) : ORIGIN = 0x14000, LENGTH = 0x30000 - 0x14000
    boot_keep(rw) : ORIGIN = 0x31ac0, LENGTH = 0x20
}

SECTIONS {
    .text : {
        KEEP(*(.text.entry))
        *(.text*)
        *(.ram_code*)
        *(.rodata*)
        . = ALIGN(4);
    } > ram

    .data : {
        *(.data*)
        *(.sdata*)
        . = ALIGN(4);
    } > ram

    .bss (NOLOAD) : {
        *(.bss*)
        *(.sbss*)
        *(COMMON)
        . = ALIGN(4);
    } > ram

    heap_start = ALIGN(8);
    heap_end = ORIGIN(ram) + LENGTH(ram);

    bss_start = ADDR(.bss);
    bss_end = bss_start + SIZEOF(.bss);

    /* boot::Keep, kept across resets (src/soc/ac636n/boot.cpp), the same address as the flashed firmware */
    .boot_keep (NOLOAD) : {
        KEEP(*(.boot_keep))
    } > boot_keep

    /* no constructors are run, globals must be constant-initialized */
    ASSERT(SIZEOF(.init_array) == 0, "dynamic initialization of globals is not supported")
    /* coroutine frames and the like (the keyboard used 1.2 KiB) */
    ASSERT(heap_end - heap_start >= 0x800, "less than 2 KiB of heap left in the ram image")
}
