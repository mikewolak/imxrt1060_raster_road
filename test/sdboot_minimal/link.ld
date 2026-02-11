/*
 * Minimal Linker Script for SD Boot Test
 * Loads entire app to ITCM at 0x1000 (SD offset 0x1000 -> ITCM 0x1000)
 */

ENTRY(Reset_Handler)

MEMORY
{
  /* After SD boot, app is at ITCM 0x1000 (copied from SD offset 0x1000) */
  m_text (RX)  : ORIGIN = 0x00001000, LENGTH = 0x0001F000  /* ITCM */
}

SECTIONS
{
  .text :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
  } > m_text

  .stack :
  {
    . = ALIGN(8);
    *(.stack)
    . = ALIGN(8);
  } > m_text

  .data :
  {
    . = ALIGN(4);
    *(.data*)
    . = ALIGN(4);
  } > m_text

  .bss :
  {
    . = ALIGN(4);
    __bss_start__ = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    __bss_end__ = .;
  } > m_text
}
