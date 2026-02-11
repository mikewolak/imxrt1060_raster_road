/* Linker script for OCRAM boot test - NO DCD needed
 *
 * OCRAM is already available at boot, no initialization required.
 * Boot ROM can copy directly to OCRAM without any DCD.
 *
 * SD boot image layout:
 *   SD offset 0x000: Padding
 *   SD offset 0x400: IVT (points to boot_data with start=0x20200000)
 *   SD offset 0x1000: Vector table and code
 */
ENTRY(Reset_Handler)

MEMORY
{
    /* OCRAM: 768KB available (0x20200000 - 0x202BFFFF) */
    /* Place code at 0x20201000, leaving 4KB for boot header */
    OCRAM (rwx) : ORIGIN = 0x20201000, LENGTH = 0xBE000
}

SECTIONS
{
    .text 0x20201000 :
    {
        KEEP(*(.isr_vector))
        *(.text*)
        *(.rodata*)
    } > OCRAM

    .data :
    {
        *(.data*)
    } > OCRAM

    .bss (NOLOAD) :
    {
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        __bss_end__ = .;
    } > OCRAM

    /DISCARD/ :
    {
        *(.ARM.*)
        *(.comment)
        *(.debug*)
    }
}
