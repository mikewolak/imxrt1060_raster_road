/* Linker script for SDRAM boot test - code at 0x80001000
 *
 * SD boot image layout:
 *   SD offset 0x000: Padding (zeros)
 *   SD offset 0x400: IVT (written by sd_boot_writer)
 *   SD offset 0x1000: Vector table and code (this binary)
 *
 * Boot ROM copies entire image to RAM starting at boot_data.start.
 * For code at 0x80001000, boot_data.start = 0x80000000, so:
 *   SD offset 0x1000 -> RAM 0x80001000
 */
ENTRY(Reset_Handler)

MEMORY
{
    /* Boot header area is reserved by sd_boot_writer */
    /* Firmware goes at 0x80001000 (after 4KB header area) */
    SDRAM (rwx) : ORIGIN = 0x80001000, LENGTH = 0x1F000
}

SECTIONS
{
    /* Place vector table first, at exact origin */
    .text 0x80001000 :
    {
        KEEP(*(.isr_vector))
        *(.text*)
        *(.rodata*)
    } > SDRAM

    .data :
    {
        *(.data*)
    } > SDRAM

    .bss (NOLOAD) :
    {
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        __bss_end__ = .;
    } > SDRAM

    /DISCARD/ :
    {
        *(.ARM.*)
        *(.comment)
        *(.debug*)
    }
}
