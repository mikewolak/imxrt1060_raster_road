/**
 * fault_handler.c - Fault Handler for MIMXRT1060-EVK
 *
 * Captures CPU state on HardFault and displays crash screen on LCD.
 * All fault handlers (HardFault, MemManage, BusFault, UsageFault) are
 * routed through the same handler for unified crash reporting.
 */

#include "fsl_common.h"
#include "fsl_gpt.h"
#include <stdint.h>

/* External crash screen function */
extern void CrashScreen_Show(volatile void *info_ptr);

/* External timer for uptime */
extern uint32_t Timer_GetUs(void);

/**
 * Fault information structure
 */
typedef struct {
    uint32_t magic;
    uint32_t r0, r1, r2, r3, r12;
    uint32_t lr, pc, xpsr;
    uint32_t cfsr, hfsr, bfar, mmfar;
    uint32_t sp;
    uint32_t uptime_ms;
} FaultInfo_t;

/* Static storage for fault info */
static FaultInfo_t fault_info;

/**
 * HardFault handler C implementation
 * Called by assembly wrapper with stack frame pointer
 */
void HardFault_Handler_C(uint32_t *stack_frame)
{
    /* Save fault info from stack frame */
    fault_info.magic = 0xDEADBEEF;
    fault_info.r0 = stack_frame[0];
    fault_info.r1 = stack_frame[1];
    fault_info.r2 = stack_frame[2];
    fault_info.r3 = stack_frame[3];
    fault_info.r12 = stack_frame[4];
    fault_info.lr = stack_frame[5];
    fault_info.pc = stack_frame[6];
    fault_info.xpsr = stack_frame[7];

    /* Save fault status registers */
    fault_info.cfsr = SCB->CFSR;
    fault_info.hfsr = SCB->HFSR;
    fault_info.bfar = SCB->BFAR;
    fault_info.mmfar = SCB->MMFAR;

    /* Save stack pointer and uptime */
    fault_info.sp = (uint32_t)stack_frame;
    fault_info.uptime_ms = Timer_GetUs() / 1000;

    /* Show crash screen */
    CrashScreen_Show(&fault_info);

    /* Halt - breakpoint for debugger, then spin */
    __asm volatile("bkpt #0");
    while (1);
}

/**
 * HardFault handler assembly wrapper
 *
 * Determines which stack pointer (MSP or PSP) was in use when
 * the fault occurred, then calls the C handler with that pointer.
 */
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile(
        "tst lr, #4          \n"  /* Test bit 2 of EXC_RETURN */
        "ite eq              \n"  /* If-Then-Else */
        "mrseq r0, msp       \n"  /* If bit 0: use Main Stack Pointer */
        "mrsne r0, psp       \n"  /* Else: use Process Stack Pointer */
        "b HardFault_Handler_C \n"  /* Jump to C handler */
    );
}

/**
 * MemManage, BusFault, UsageFault handlers
 * All routed to HardFault_Handler for unified handling
 */
void MemManage_Handler(void) __attribute__((alias("HardFault_Handler")));
void BusFault_Handler(void)  __attribute__((alias("HardFault_Handler")));
void UsageFault_Handler(void) __attribute__((alias("HardFault_Handler")));
