/* NanoMP3 firmware, two parts:
 *  RAM  (16 KB on-chip, in the bitstream): start-up, boot loader, drivers, the MP3 front end,
 *       all data, bss and the stack;
 *  XRAM (SDRAM at 0x1040_0000, loaded from NANOMP3.BIN by the boot loader): everything else. */
MEMORY {
    RAM  (rwx) : ORIGIN = 0x00000000, LENGTH = 16K
    XRAM (rx)  : ORIGIN = 0x10400000, LENGTH = 1M
}
ENTRY(_start)
SECTIONS {
    .text : {
        KEEP(*(.text.start))
        *crt0.o(.text .text.*) *boot.o(.text .text.*) *lib.o(.text .text.*)
        *hal/sd.o(.text .text.*) *hal/uart.o(.text .text.*) *hal/l3d_hal.o(.text .text.*)
        *mp3/mp3fe.o(.text .text.*) *mp3/mp3file.o(.text .text.*)
        *(.fast .fast.*)
    } > RAM
    .rodata : {
        *boot.o(.rodata .rodata.* .srodata .srodata.*) *lib.o(.rodata .rodata.* .srodata .srodata.*)
        *hal/sd.o(.rodata .rodata.* .srodata .srodata.*) *mp3/mp3fe.o(.rodata .rodata.* .srodata .srodata.*)
        *mp3/mp3file.o(.rodata .rodata.* .srodata .srodata.*)
        . = ALIGN(4);
        __ro_end = .;
    } > RAM
    .data : { *(.data .data.* .sdata .sdata.*) } > RAM
    .bss (NOLOAD) : ALIGN(4) { __bss_start = .; *(.bss .bss.* .sbss .sbss.* COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    __ram_used = .;
    __stack_top = ORIGIN(RAM) + LENGTH(RAM);
    ASSERT(__bss_end <= 0x3800, "less than 2 KB left for the stack")   /* checked before relaxation */

    .xtext : { __xram_start = .; *(.text .text.*) } > XRAM
    .xrodata : { *(.rodata .rodata.* .srodata .srodata.*) . = ALIGN(4); __xram_end = .; } > XRAM
    /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.eh_frame*) }
}
