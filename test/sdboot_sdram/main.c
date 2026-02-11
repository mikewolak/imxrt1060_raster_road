/* SDRAM Boot Diagnostic Test
 *
 * Boots from SDRAM and outputs diagnostics to UART1 (debug console).
 * Uses boot ROM default clocks - no PLL changes in DCD.
 */

#include <stdint.h>

/* LPUART1 for debug output (runs on PERCLK at boot ROM defaults) */
#define LPUART1_BASE    0x40184000
#define LPUART1_STAT    (*(volatile uint32_t *)(LPUART1_BASE + 0x14))
#define LPUART1_DATA    (*(volatile uint32_t *)(LPUART1_BASE + 0x1C))
#define LPUART1_CTRL    (*(volatile uint32_t *)(LPUART1_BASE + 0x18))
#define LPUART1_BAUD    (*(volatile uint32_t *)(LPUART1_BASE + 0x10))

/* GPIO1 for LED on MIMXRT1060-EVKB */
#define GPIO1_BASE      0x401B8000
#define GPIO1_DR        (*(volatile uint32_t *)(GPIO1_BASE + 0x00))
#define GPIO1_GDIR      (*(volatile uint32_t *)(GPIO1_BASE + 0x04))

/* LED is on GPIO1_IO09 (active low on EVKB) */
#define LED_PIN         9

/* IOMUXC for LPUART1 TX (GPIO_AD_B0_12) and GPIO1_IO09 */
#define IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_12  (*(volatile uint32_t *)0x401F80EC)
#define IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_12  (*(volatile uint32_t *)0x401F82DC)
#define IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_09  (*(volatile uint32_t *)0x401F80E0)
#define IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_09  (*(volatile uint32_t *)0x401F82D0)

/* CCM clock gates */
#define CCM_CCGR0       (*(volatile uint32_t *)0x400FC068)
#define CCM_CCGR1       (*(volatile uint32_t *)0x400FC06C)
#define CCM_CCGR5       (*(volatile uint32_t *)0x400FC07C)

/* CCM serial clock divider - controls UART clock source */
#define CCM_CSCDR1      (*(volatile uint32_t *)0x400FC024)

/* CCM registers for clock info */
#define CCM_CBCDR       (*(volatile uint32_t *)0x400FC014)
#define CCM_ANALOG_PLL_SYS  (*(volatile uint32_t *)0x400D8030)

/* Stack at top of DTCM (128KB) */
#define STACK_TOP       0x20020000

void delay(volatile uint32_t count) {
    while (count--) __asm__("nop");
}

void uart_putc(char c) {
    /* Wait for TX ready */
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
    /* Enable LPUART1 clock */
    CCM_CCGR5 |= (3 << 24);

    /* Switch UART clock source to 24MHz OSC (bit 6 = 1)
     * This gives predictable timing regardless of PLL config */
    CCM_CSCDR1 = (CCM_CSCDR1 & ~0x3F) | (1 << 6);  /* UART_CLK_SEL=1 (osc), PODF=0 */

    /* Configure GPIO_AD_B0_12 as LPUART1_TX (mux mode 2) */
    IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_12 = 2;
    IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_12 = 0x10B0;

    /* Disable UART first */
    LPUART1_CTRL = 0;

    /* Configure baud rate for ~115200 at 24MHz OSC
     * At 24MHz: OSR=16, SBR=13 gives 24000000/(16*13) = 115384 baud */
    LPUART1_BAUD = (15 << 24) | 13;  /* OSR=16, SBR=13 for 24MHz */

    /* Enable TX */
    LPUART1_CTRL = (1 << 19);  /* TE */
}

void led_init(void) {
    /* Enable GPIO1 clock */
    CCM_CCGR1 |= (3 << 26);

    /* Configure GPIO_AD_B0_09 as GPIO (mux mode 5) */
    IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_09 = 5;
    IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_09 = 0x10B0;

    /* Set GPIO1_IO09 as output, LED ON initially */
    GPIO1_GDIR |= (1 << LED_PIN);
    GPIO1_DR &= ~(1 << LED_PIN);  /* LED ON (active low) */
}

void Reset_Handler(void) {
    /* Turn on LED immediately - visual indication we're running */
    CCM_CCGR1 |= (3 << 26);
    IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_09 = 5;
    GPIO1_GDIR |= (1 << LED_PIN);
    GPIO1_DR &= ~(1 << LED_PIN);  /* LED ON */

    /* Initialize UART */
    uart_init();

    /* Output banner */
    uart_puts("\n\n");
    uart_puts("=================================\n");
    uart_puts("SDRAM Boot Diagnostic Test\n");
    uart_puts("=================================\n");
    uart_puts("We are ALIVE!\n\n");

    /* Show current clock configuration */
    uart_puts("Clock Status:\n");
    uart_puts("  CCM_CBCDR:       ");
    uart_puthex(CCM_CBCDR);
    uart_puts("\n");
    uart_puts("  CCM_ANALOG_PLL:  ");
    uart_puthex(CCM_ANALOG_PLL_SYS);
    uart_puts("\n\n");

    /* Show where we're running from */
    uint32_t pc;
    __asm__ volatile("mov %0, pc" : "=r"(pc));
    uart_puts("Running from PC:   ");
    uart_puthex(pc);
    uart_puts("\n");
    uart_puts("(Should be 0x800xxxxx for SDRAM)\n\n");

    /* Blink LED to show we're still running */
    uart_puts("Starting LED blink loop...\n");

    int count = 0;
    while (1) {
        GPIO1_DR &= ~(1 << LED_PIN);  /* LED ON */
        delay(5000000);  /* ~25x more for 600MHz CPU */
        GPIO1_DR |= (1 << LED_PIN);   /* LED OFF */
        delay(5000000);

        count++;
        if ((count % 10) == 0) {
            uart_puts("Blink count: ");
            uart_puthex(count);
            uart_puts("\n");
        }
    }
}

/* Default handlers */
void Default_Handler(void) {
    uart_puts("\n!!! FAULT !!!\n");
    while(1);
}
void NMI_Handler(void) __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void) __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));

/* Vector table - will be at SDRAM 0x80001000 */
__attribute__((section(".isr_vector"), used))
uint32_t vectors[] = {
    STACK_TOP,                    /* Initial stack pointer (in DTCM) */
    (uint32_t)Reset_Handler,      /* Reset */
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
