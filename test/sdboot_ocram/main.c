/* OCRAM Boot Test - NO DCD, NO SDRAM
 *
 * Tests SD boot to OCRAM. If this works, SD boot is fine
 * and the problem is SDRAM/DCD related.
 */

#include <stdint.h>

/* LPUART1 for debug output */
#define LPUART1_BASE    0x40184000
#define LPUART1_STAT    (*(volatile uint32_t *)(LPUART1_BASE + 0x14))
#define LPUART1_DATA    (*(volatile uint32_t *)(LPUART1_BASE + 0x1C))
#define LPUART1_CTRL    (*(volatile uint32_t *)(LPUART1_BASE + 0x18))
#define LPUART1_BAUD    (*(volatile uint32_t *)(LPUART1_BASE + 0x10))

/* GPIO1 for LED */
#define GPIO1_BASE      0x401B8000
#define GPIO1_DR        (*(volatile uint32_t *)(GPIO1_BASE + 0x00))
#define GPIO1_GDIR      (*(volatile uint32_t *)(GPIO1_BASE + 0x04))

#define LED_PIN         9

/* IOMUXC */
#define IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_12  (*(volatile uint32_t *)0x401F80EC)
#define IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_12  (*(volatile uint32_t *)0x401F82DC)
#define IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_09  (*(volatile uint32_t *)0x401F80E0)
#define IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_09  (*(volatile uint32_t *)0x401F82D0)

/* CCM clock gates */
#define CCM_CCGR1       (*(volatile uint32_t *)0x400FC06C)
#define CCM_CCGR5       (*(volatile uint32_t *)0x400FC07C)

/* Stack at top of OCRAM */
#define STACK_TOP       0x20280000

void delay(volatile uint32_t count) {
    while (count--) __asm__("nop");
}

void uart_putc(char c) {
    while (!(LPUART1_STAT & (1 << 23)));
    LPUART1_DATA = c;
}

void uart_puts(const char *s) {
    while (*s) {
        if (*s == '\n') uart_putc('\r');
        uart_putc(*s++);
    }
}

void uart_puthex(uint32_t val) {
    const char hex[] = "0123456789ABCDEF";
    uart_puts("0x");
    for (int i = 28; i >= 0; i -= 4) {
        uart_putc(hex[(val >> i) & 0xF]);
    }
}

void uart_init(void) {
    CCM_CCGR5 |= (3 << 24);  /* LPUART1 clock */
    IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_12 = 2;  /* LPUART1_TX */
    IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_12 = 0x10B0;
    LPUART1_CTRL = 0;
    LPUART1_BAUD = (15 << 24) | 13;  /* 115200 @ 24MHz */
    LPUART1_CTRL = (1 << 19);  /* TE */
}

void Reset_Handler(void) {
    /* LED on immediately */
    CCM_CCGR1 |= (3 << 26);
    IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_09 = 5;
    GPIO1_GDIR |= (1 << LED_PIN);
    GPIO1_DR &= ~(1 << LED_PIN);  /* LED ON */

    uart_init();

    uart_puts("\n\n");
    uart_puts("=================================\n");
    uart_puts("OCRAM Boot Test - NO DCD!\n");
    uart_puts("=================================\n");
    uart_puts("SD BOOT TO OCRAM WORKS!\n\n");

    uint32_t pc;
    __asm__ volatile("mov %0, pc" : "=r"(pc));
    uart_puts("Running from PC: ");
    uart_puthex(pc);
    uart_puts("\n(Should be 0x202xxxxx for OCRAM)\n\n");

    uart_puts("Blinking LED...\n");

    int count = 0;
    while (1) {
        GPIO1_DR &= ~(1 << LED_PIN);
        delay(200000);
        GPIO1_DR |= (1 << LED_PIN);
        delay(200000);
        count++;
        if ((count % 10) == 0) {
            uart_puts("Blink: ");
            uart_puthex(count);
            uart_puts("\n");
        }
    }
}

void Default_Handler(void) { while(1); }
void NMI_Handler(void) __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void) __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));

/* Vector table at OCRAM start */
__attribute__((section(".isr_vector"), used))
uint32_t vectors[] = {
    STACK_TOP,
    (uint32_t)Reset_Handler,
    (uint32_t)NMI_Handler,
    (uint32_t)HardFault_Handler,
    (uint32_t)MemManage_Handler,
    (uint32_t)BusFault_Handler,
    (uint32_t)UsageFault_Handler,
    0, 0, 0, 0,
    (uint32_t)SVC_Handler,
    (uint32_t)DebugMon_Handler,
    0,
    (uint32_t)PendSV_Handler,
    (uint32_t)SysTick_Handler,
};
