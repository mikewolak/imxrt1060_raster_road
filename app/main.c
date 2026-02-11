/*
 * Copyright (c) 2015, Freescale Semiconductor, Inc.
 * Copyright 2016-2020 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "pin_mux.h"
#include "clock_config.h"
#include "board.h"
#include "sdram.h"
#include "fsl_debug_console.h"
#include "fsl_gpio.h"
#include "fsl_gpt.h"
#include "fsl_cache.h"
#include "audio_driver.h"
#include "audio_test_tones.h"
#include "gamepad.h"
#include "lcd_driver.h"
#include "sd_manager.h"
#include "sd_benchmark.h"
#include "network_manager.h"
#include "tcp_test.h"
#include "gdb_server.h"
#include "firmware_receiver.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/
#define EXAMPLE_LED_GPIO     BOARD_USER_LED_GPIO
#define EXAMPLE_LED_GPIO_PIN BOARD_USER_LED_GPIO_PIN

/* GPT2 timer for timing measurements */
#define TIMER_GPT            GPT2
#define TIMER_GPT_IRQn       GPT2_IRQn

/* GPT1 timer for 60 Hz audio/LED interrupt */
#define AUDIO_GPT            GPT1
#define AUDIO_GPT_IRQn       GPT1_IRQn
#define AUDIO_GPT_IRQHandler GPT1_IRQHandler
#define AUDIO_TIMER_HZ       60U
#define LED_TOGGLE_TICKS     30U

/*******************************************************************************
 * Prototypes
 ******************************************************************************/
static void Timer_Init(void);
static void AudioTimer_Init(void);
uint32_t Timer_GetUs(void);
static void Audio_TopUpBuffer(void);

/*******************************************************************************
 * Variables
 ******************************************************************************/
static uint32_t g_timerTicksPerUs = 1;
static volatile uint32_t g_audioTimerTicks = 0;

/* Audio test tone state */
static const int16_t *g_audioTone = NULL;
static uint32_t g_audioToneLength = 0;
static uint32_t g_audioToneOffset = 0;
static bool g_audioEnabled = false;

/*******************************************************************************
 * Code
 ******************************************************************************/

static void Audio_TopUpBuffer(void)
{
    if (!g_audioEnabled || g_audioTone == NULL)
        return;

    uint32_t space = Audio_GetAvailableSpace();
    while (space > 0)
    {
        uint32_t remaining = g_audioToneLength - g_audioToneOffset;
        uint32_t toSubmit = (space < remaining) ? space : remaining;

        uint32_t submitted = Audio_SubmitSamples(
            &g_audioTone[g_audioToneOffset * 2],
            toSubmit
        );

        if (submitted == 0)
            break;

        g_audioToneOffset = (g_audioToneOffset + submitted) % g_audioToneLength;
        space -= submitted;
    }
}

void AUDIO_GPT_IRQHandler(void)
{
    GPT_ClearStatusFlags(AUDIO_GPT, kGPT_OutputCompare1Flag);
    Audio_TopUpBuffer();
    g_audioTimerTicks++;

#ifndef ENET_ENABLED
    if (g_audioTimerTicks >= LED_TOGGLE_TICKS)
    {
        g_audioTimerTicks = 0;
        GPIO_PortToggle(EXAMPLE_LED_GPIO, 1u << EXAMPLE_LED_GPIO_PIN);
    }
#else
    if (g_audioTimerTicks >= LED_TOGGLE_TICKS)
        g_audioTimerTicks = 0;
#endif
}

static void AudioTimer_Init(void)
{
    gpt_config_t gptConfig;
    uint32_t gptClkFreq, compareValue;

    CLOCK_EnableClock(kCLOCK_Gpt1);
    GPT_GetDefaultConfig(&gptConfig);
    gptConfig.clockSource = kGPT_ClockSource_Periph;
    gptConfig.divider = 1;
    gptConfig.enableFreeRun = false;
    GPT_Init(AUDIO_GPT, &gptConfig);

    gptClkFreq = CLOCK_GetFreq(kCLOCK_PerClk);
    compareValue = gptClkFreq / AUDIO_TIMER_HZ;
    GPT_SetOutputCompareValue(AUDIO_GPT, kGPT_OutputCompare_Channel1, compareValue);
    GPT_EnableInterrupts(AUDIO_GPT, kGPT_OutputCompare1InterruptEnable);
    NVIC_SetPriority(AUDIO_GPT_IRQn, 3);
    EnableIRQ(AUDIO_GPT_IRQn);
    GPT_StartTimer(AUDIO_GPT);
}

static void Timer_Init(void)
{
    gpt_config_t gptConfig;

    CLOCK_EnableClock(kCLOCK_Gpt2);
    GPT_GetDefaultConfig(&gptConfig);
    gptConfig.clockSource = kGPT_ClockSource_Periph;
    gptConfig.divider = 1;
    gptConfig.enableFreeRun = true;
    GPT_Init(TIMER_GPT, &gptConfig);

    g_timerTicksPerUs = CLOCK_GetFreq(kCLOCK_PerClk) / 1000000U;
    if (g_timerTicksPerUs == 0) g_timerTicksPerUs = 1;

    GPT_StartTimer(TIMER_GPT);
}

uint32_t Timer_GetUs(void)
{
    return GPT_GetCurrentTimerCount(TIMER_GPT) / g_timerTicksPerUs;
}

int main(void)
{
#ifndef ENET_ENABLED
    gpio_pin_config_t led_config = {kGPIO_DigitalOutput, 0, kGPIO_NoIntmode};
#endif

    /* Board initialization */
    BOARD_ConfigMPU();
    BOARD_InitBootPins();
    BOARD_InitBootClocks();

    /* Configure SEMC clock for SDRAM */
    CLOCK_InitSysPfd(kCLOCK_Pfd2, 24);
    CLOCK_SetMux(kCLOCK_SemcMux, 1);
    CLOCK_SetDiv(kCLOCK_SemcDiv, 1);

    BOARD_InitDebugConsole();

    SCB_EnableICache();
    SCB_EnableDCache();

    PRINTF("\r\n==============================================\r\n");
    PRINTF(" i.MX RT1060-EVK BSP Demo\r\n");
    PRINTF("==============================================\r\n");

    PRINTF("CPU Clock:  %d MHz\r\n", CLOCK_GetFreq(kCLOCK_CpuClk) / 1000000);
    PRINTF("SEMC Clock: %d MHz\r\n", CLOCK_GetFreq(kCLOCK_SemcClk) / 1000000);

#ifndef ENET_ENABLED
    GPIO_PinInit(EXAMPLE_LED_GPIO, EXAMPLE_LED_GPIO_PIN, &led_config);
#endif

    Timer_Init();

    /* Initialize SDRAM */
    PRINTF("\r\nInitializing SDRAM...\r\n");
    if (SDRAM_Init() != kStatus_Success)
    {
        PRINTF("SDRAM Init FAILED!\r\n");
        while (1) {}
    }
    PRINTF("SDRAM: 32MB at 0x%08X\r\n", SDRAM_BASE_ADDRESS);
    SDRAM_ConfigureMPU();

    /* Initialize LCD with SMPTE color bars */
    PRINTF("\r\nInitializing LCD...\r\n");
    LCD_Init();
    LCD_DrawSMPTEBars();
    LCD_SwapBuffers();
    LCD_WaitForSwap();
    PRINTF("LCD: 480x272 RGB565, SMPTE color bars\r\n");

    /* Initialize USB Host for gamepad */
    PRINTF("\r\nInitializing USB Host...\r\n");
    Gamepad_Init();

    /* Initialize audio */
    PRINTF("\r\nInitializing Audio...\r\n");
    AudioTestTone_Init();

    if (Audio_Init() == kStatus_Success)
    {
        g_audioTone = AudioTestTone_Get440Hz_48k_16bit();
        g_audioToneLength = TONE_48K_NUM_SAMPLES;
        g_audioToneOffset = 0;
        g_audioEnabled = true;

        AudioTimer_Init();
        Audio_TopUpBuffer();
        Audio_TopUpBuffer();
        Audio_TopUpBuffer();
        Audio_TopUpBuffer();
        Audio_Start();

        PRINTF("Audio: 440 Hz tone at 48 kHz stereo\r\n");
    }
    else
    {
        PRINTF("Audio Init FAILED\r\n");
        g_audioEnabled = false;
    }

    /* Initialize SD Card */
    PRINTF("\r\nInitializing SD Card...\r\n");
    SDManager_Init();
    /* Process card insert event to trigger mount */
    SDManager_Task();
    SDManager_PrintStatus();

    /* Run SD benchmark if enabled and card is mounted */
#ifdef SD_BENCHMARK_ENABLED
    if (SDManager_IsMounted())
    {
        SDBenchmark_RunAll();
    }
#endif

    /* Initialize Ethernet / LWIP */
    PRINTF("\r\nInitializing Ethernet...\r\n");
    if (Network_Init())
    {
        Network_PrintStatus();

        if (TcpTest_Init())
        {
            PRINTF("TCP Test: Server ready on port %d\r\n", TCP_TEST_PORT);
        }

        /* Initialize GDB remote server */
        GdbServer_Init();

        /* Initialize firmware receiver for SD boot image updates */
        FirmwareReceiver_Init();
    }
    else
    {
        PRINTF("Network Init FAILED\r\n");
    }

    PRINTF("\r\nMain loop running...\r\n");
#ifndef ENET_ENABLED
    PRINTF("LED: 500ms blink\r\n");
#endif
    PRINTF("\r\n");

    /* Main loop - just poll peripherals */
    while (1)
    {
        Gamepad_Task();
        SDManager_Task();
        Network_Task();
        GdbServer_Task();  /* Must be after Network_Task to be outside LWIP */
        GdbServer_RamTestFunc();  /* Test function in ITCM for FPB breakpoints */
        FirmwareReceiver_Task();
    }
}
