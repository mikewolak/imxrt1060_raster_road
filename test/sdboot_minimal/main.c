/*
 * Minimal SD Boot Test - LED Blinker
 *
 * This tiny application tests if SD boot works at all.
 * Loads to ITCM (no SDRAM/DCD needed).
 * Blinks USER_LED on GPIO1_IO09.
 */

#include <stdint.h>

/* Register definitions */
#define CCM_CCGR1           (*(volatile uint32_t *)0x400FC06C)
#define IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_09  (*(volatile uint32_t *)0x401F80E0)
#define IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_09  (*(volatile uint32_t *)0x401F82D0)
#define GPIO1_GDIR          (*(volatile uint32_t *)0x401B8004)
#define GPIO1_DR            (*(volatile uint32_t *)0x401B8000)

#define LED_PIN             (1U << 9)  /* GPIO1_IO09 = USER_LED */

/* Dummy interrupt handlers */
void NMI_Handler(void) { while(1); }
void HardFault_Handler(void) { while(1); }
void MemManage_Handler(void) { while(1); }
void BusFault_Handler(void) { while(1); }
void UsageFault_Handler(void) { while(1); }
void SVC_Handler(void) { while(1); }
void DebugMon_Handler(void) { while(1); }
void PendSV_Handler(void) { while(1); }
void SysTick_Handler(void) { while(1); }
void Default_Handler(void) { while(1); }

/* Stack */
static uint32_t stack[256] __attribute__((used, section(".stack")));
extern void Reset_Handler(void);

/* Vector table at start of image */
__attribute__((section(".isr_vector"), used))
const uint32_t vectors[] = {
    (uint32_t)&stack[256],      /* Initial SP */
    (uint32_t)Reset_Handler,    /* Reset */
    (uint32_t)NMI_Handler,
    (uint32_t)HardFault_Handler,
    (uint32_t)MemManage_Handler,
    (uint32_t)BusFault_Handler,
    (uint32_t)UsageFault_Handler,
    0, 0, 0, 0,                 /* Reserved */
    (uint32_t)SVC_Handler,
    (uint32_t)DebugMon_Handler,
    0,
    (uint32_t)PendSV_Handler,
    (uint32_t)SysTick_Handler,
};

static void delay(volatile uint32_t count) {
    while (count--) {
        __asm volatile("nop");
    }
}

void Reset_Handler(void) {
    /* Enable GPIO1 clock */
    CCM_CCGR1 |= (3U << 26);  /* CG13 = GPIO1 */

    /* Configure GPIO_AD_B0_09 as GPIO (ALT5) */
    IOMUXC_SW_MUX_CTL_PAD_GPIO_AD_B0_09 = 5;  /* ALT5 = GPIO1_IO09 */
    IOMUXC_SW_PAD_CTL_PAD_GPIO_AD_B0_09 = 0x10B0;  /* Drive strength */

    /* Set as output */
    GPIO1_GDIR |= LED_PIN;

    /* Blink forever */
    while (1) {
        GPIO1_DR |= LED_PIN;   /* LED on */
        delay(5000000);
        GPIO1_DR &= ~LED_PIN;  /* LED off */
        delay(5000000);
    }
}
