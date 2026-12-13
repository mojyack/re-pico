#if CONFIG_HALOW
#define FLASH_SIZE (CONFIG_HALOW_FW_STORE_ADDR - 0x08000000) /* halow fw store follows */
#else
#define FLASH_SIZE 2048k
#endif

ENTRY(vector);

MEMORY {
    flash(rx) : ORIGIN = 0x08000000, LENGTH = FLASH_SIZE
    sram(rwx) : ORIGIN = 0x20000000, LENGTH = 768k /* SRAM1+2+3, contiguous */
}

SECTIONS {
    .text : {
        KEEP(*(.vector))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > flash

    .bss : {
        *(.bss*)
        . = ALIGN(4);
    } > sram

    .data : {
        *(.data*)
        . = ALIGN(4);
    } > sram AT > flash

    heap_start = .;

    .stack (NOLOAD) : {
        . = ORIGIN(sram) + LENGTH(sram);
        stack_top = .;
    } > sram

    bss_start = ADDR(.bss);
    bss_end = bss_start + SIZEOF(.bss);
    data_start = ADDR(.data);
    data_end = data_start + SIZEOF(.data);
    data_load = LOADADDR(.data);

    /* no constructors are run, globals must be constant-initialized */
    ASSERT(SIZEOF(.init_array) == 0, "dynamic initialization of globals is not supported")

    /DISCARD/ : {
        *(.ARM.exidx*)
    }
}
