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
#include "network_manager.h"
#include "tcp_test.h"
#include "raster_road/road.h"
#include "raster_road/text.h"
#include "raster_road/raster.h"
#include "raster_road/sprite.h"
#include "raster_road/trackmap.h"
#include "raster_road/billboard.h"
#include "raster_road/mercator.h"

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
#define AUDIO_TIMER_HZ       60U      /* 60 Hz = 16.67ms period */
#define LED_TOGGLE_TICKS     30U      /* Toggle LED every 30 ticks = 500ms */

/* CRC32 PKZIP polynomial (reversed) */
#define CRC32_POLYNOMIAL     0xEDB88320U

/* Feature flags - comment out to disable */
/* #define ENABLE_SDRAM_TEST    1 */  /* Disabled - SDRAM still init'd, just no stress test */
/* #define ENABLE_LCD_FRAMES    1 */  /* Disabled - partial rendering causes flicker */
#define ENABLE_RASTER_ROAD   1        /* Pole Position style road demo at 60 FPS */
#define ENABLE_AUDIO_TEST    1

/* Bottom marquee text */
static const char g_marquee_text[] =
    "Epromfoundry, Inc | 2026!     "
    "i.MX RT1060 Raster Engine Demo: "
    "Pole Position style road with twilight sky gradient. "
    "Bouncing balls with pool-ball physics. "
    "Running on Cortex-M7 at 600MHz!     "
    "                    ";
static int32_t g_marquee_scroll = 0;

/*******************************************************************************
 * Prototypes
 ******************************************************************************/
static void Timer_Init(void);
static void AudioTimer_Init(void);
uint32_t Timer_GetUs(void);  /* Non-static for fault_handler.c access */
static uint32_t CRC32_Calculate(const uint32_t *data, uint32_t len);
static void SDRAM_FullTest(uint32_t iteration);
static void Audio_TopUpBuffer(void);

/*******************************************************************************
 * Variables
 ******************************************************************************/
static uint32_t g_timerTicksPerUs = 1;

/* Audio timer tick counter for LED blinking */
static volatile uint32_t g_audioTimerTicks = 0;

/* FPS tracking */
static uint32_t g_frameCount = 0;
static uint32_t g_lastFpsTime = 0;
static uint32_t g_currentFps = 0;

/* Slicing-by-4 CRC32 tables (4KB total) - in DTCM for fast access */
__attribute__((section(".data"))) static uint32_t crc32_table[4][256];

/* Audio test tone state */
static const int16_t *g_audioTone = NULL;
static uint32_t g_audioToneLength = 0;
static uint32_t g_audioToneOffset = 0;
static bool g_audioEnabled = false;

/*******************************************************************************
 * Code
 ******************************************************************************/

/* Build slicing-by-4 CRC32 tables */
static void CRC32_BuildTable(void)
{
    uint32_t i, j, crc;

    /* Build standard table (table 0) */
    for (i = 0; i < 256; i++)
    {
        crc = i;
        for (j = 0; j < 8; j++)
        {
            crc = (crc >> 1) ^ ((crc & 1) ? CRC32_POLYNOMIAL : 0);
        }
        crc32_table[0][i] = crc;
    }

    /* Build extended tables for slicing-by-4 */
    for (i = 0; i < 256; i++)
    {
        crc32_table[1][i] = (crc32_table[0][i] >> 8) ^ crc32_table[0][crc32_table[0][i] & 0xFF];
        crc32_table[2][i] = (crc32_table[1][i] >> 8) ^ crc32_table[0][crc32_table[1][i] & 0xFF];
        crc32_table[3][i] = (crc32_table[2][i] >> 8) ^ crc32_table[0][crc32_table[2][i] & 0xFF];
    }
}

/*
 * Top up audio ring buffer with looped test tone.
 * Called periodically to keep buffer full for seamless DMA playback.
 */
static void Audio_TopUpBuffer(void)
{
    if (!g_audioEnabled || g_audioTone == NULL)
    {
        return;
    }

    uint32_t space = Audio_GetAvailableSpace();

    /* Fill available space with looped tone data */
    while (space > 0)
    {
        /* Calculate how many samples we can submit from current offset */
        uint32_t remaining = g_audioToneLength - g_audioToneOffset;
        uint32_t toSubmit = (space < remaining) ? space : remaining;

        /* Submit samples from current offset in tone */
        uint32_t submitted = Audio_SubmitSamples(
            &g_audioTone[g_audioToneOffset * 2],  /* *2 for stereo interleaved */
            toSubmit
        );

        if (submitted == 0)
        {
            break;  /* Buffer full or error */
        }

        /* Update offset with wraparound for seamless looping */
        g_audioToneOffset = (g_audioToneOffset + submitted) % g_audioToneLength;
        space -= submitted;
    }
}

/*
 * GPT1 IRQ Handler - 60 Hz timer for LED blinking and audio buffer management
 *
 * This interrupt serves two purposes:
 * 1. Toggle LED every 500ms for visual feedback (DISABLED when ENET enabled - pin conflict)
 * 2. Top up the audio ring buffer to prevent underruns (when not using direct tone mode)
 *
 * The ring buffer architecture decouples the producer (this timer at 60 FPS)
 * from the consumer (DMA at continuous sample rate), which is essential for A/V sync.
 */
void AUDIO_GPT_IRQHandler(void)
{
    /* Clear interrupt flag */
    GPT_ClearStatusFlags(AUDIO_GPT, kGPT_OutputCompare1Flag);

    /* Top up audio ring buffer with looped tone data.
     * This keeps the ring buffer full so DMA never underruns.
     * At 60 Hz, we submit ~800 samples/frame (48kHz) or ~735 samples/frame (44.1kHz).
     */
    Audio_TopUpBuffer();

    /* Increment tick counter */
    g_audioTimerTicks++;

#ifndef ENET_ENABLED
    /* Toggle LED every 30 ticks (500ms at 60 Hz)
     * NOTE: Disabled when ENET is enabled because GPIO1_IO09 is shared between
     * USER_LED and PHY_RESET - toggling it would reset the Ethernet PHY!
     */
    if (g_audioTimerTicks >= LED_TOGGLE_TICKS)
    {
        g_audioTimerTicks = 0;
        GPIO_PortToggle(EXAMPLE_LED_GPIO, 1u << EXAMPLE_LED_GPIO_PIN);
    }
#else
    /* Just reset counter when ENET enabled, LED blinking disabled */
    if (g_audioTimerTicks >= LED_TOGGLE_TICKS)
    {
        g_audioTimerTicks = 0;
    }
#endif
}

/* Initialize GPT1 for 60 Hz audio/LED timer interrupt */
static void AudioTimer_Init(void)
{
    gpt_config_t gptConfig;
    uint32_t gptClkFreq;
    uint32_t compareValue;

    /* Enable GPT1 clock */
    CLOCK_EnableClock(kCLOCK_Gpt1);

    GPT_GetDefaultConfig(&gptConfig);
    gptConfig.clockSource = kGPT_ClockSource_Periph;
    gptConfig.divider = 1;
    gptConfig.enableFreeRun = false;  /* Reset on compare match for periodic timer */
    GPT_Init(AUDIO_GPT, &gptConfig);

    /* Calculate compare value for 60 Hz (16.67 ms period) */
    gptClkFreq = CLOCK_GetFreq(kCLOCK_PerClk);
    compareValue = gptClkFreq / AUDIO_TIMER_HZ;

    /* Set output compare value for channel 1 */
    GPT_SetOutputCompareValue(AUDIO_GPT, kGPT_OutputCompare_Channel1, compareValue);

    /* Enable output compare interrupt */
    GPT_EnableInterrupts(AUDIO_GPT, kGPT_OutputCompare1InterruptEnable);

    /* Enable IRQ in NVIC */
    NVIC_SetPriority(AUDIO_GPT_IRQn, 3);  /* Medium priority */
    EnableIRQ(AUDIO_GPT_IRQn);

    /* Start timer */
    GPT_StartTimer(AUDIO_GPT);
}

/* Optimized CRC32 using slicing-by-4 and 64-bit loads */
static uint32_t CRC32_Calculate(const uint32_t *data, uint32_t wordCount)
{
    uint32_t crc = 0xFFFFFFFF;
    const uint32_t *ptr = data;
    const uint32_t *end = data + wordCount;
    register uint32_t d0, d1;

    /* Process 8 bytes (2 words) per iteration using LDRD */
    while (ptr < end)
    {
        /* 64-bit load using LDRD */
        __asm volatile("ldrd %0, %1, [%2], #8" : "=r"(d0), "=r"(d1), "+r"(ptr) : : );

        /* Process first word - slicing-by-4: all 4 table lookups can execute in parallel */
        d0 ^= crc;
        crc = crc32_table[3][d0 & 0xFF] ^
              crc32_table[2][(d0 >> 8) & 0xFF] ^
              crc32_table[1][(d0 >> 16) & 0xFF] ^
              crc32_table[0][d0 >> 24];

        /* Process second word */
        d1 ^= crc;
        crc = crc32_table[3][d1 & 0xFF] ^
              crc32_table[2][(d1 >> 8) & 0xFF] ^
              crc32_table[1][(d1 >> 16) & 0xFF] ^
              crc32_table[0][d1 >> 24];
    }

    return crc ^ 0xFFFFFFFF;
}

/* Initialize GPT timer for microsecond timing */
static void Timer_Init(void)
{
    gpt_config_t gptConfig;

    /* Enable GPT2 clock */
    CLOCK_EnableClock(kCLOCK_Gpt2);

    GPT_GetDefaultConfig(&gptConfig);
    gptConfig.clockSource = kGPT_ClockSource_Periph;
    gptConfig.divider = 1;
    gptConfig.enableFreeRun = true;
    GPT_Init(TIMER_GPT, &gptConfig);

    /* Calculate ticks per microsecond */
    g_timerTicksPerUs = CLOCK_GetFreq(kCLOCK_PerClk) / 1000000U;
    if (g_timerTicksPerUs == 0) g_timerTicksPerUs = 1;

    GPT_StartTimer(TIMER_GPT);
}

/* Get elapsed time in microseconds */
uint32_t Timer_GetUs(void)
{
    return GPT_GetCurrentTimerCount(TIMER_GPT) / g_timerTicksPerUs;
}

/* Write 32MB to SDRAM */
static void SDRAM_Write32MB(uint32_t *sdram, uint32_t seed)
{
    uint32_t *ptr = sdram;
    uint32_t count = SDRAM_SIZE_WORDS;
    uint32_t i, val0, val1;

    for (i = 0; i < count; i += 2)
    {
        val0 = seed ^ i ^ (i << 16);
        val1 = seed ^ (i + 1) ^ ((i + 1) << 16);
        __asm volatile("strd %0, %1, [%2]" : : "r"(val0), "r"(val1), "r"(ptr) : "memory");
        ptr += 2;
    }
}

/* Raw read 32MB from SDRAM */
static uint32_t SDRAM_RawRead32MB(uint32_t *sdram)
{
    register uint32_t *ptr = sdram;
    register uint32_t d0, d1;
    register uint32_t sum = 0;
    uint32_t i;

    for (i = 0; i < SDRAM_SIZE_WORDS; i += 2)
    {
        __asm volatile("ldrd %0, %1, [%2]" : "=r"(d0), "=r"(d1) : "r"(ptr) : );
        ptr += 2;
        sum += d0 + d1;
    }
    return sum;
}

/* Verify 32MB SDRAM */
static uint32_t SDRAM_Verify32MB(uint32_t *sdram, uint32_t seed, uint32_t *err_addr, uint32_t *err_exp, uint32_t *err_got)
{
    uint32_t *ptr = sdram;
    uint32_t got0, got1, exp0, exp1;
    uint32_t errors = 0;
    uint32_t i;

    for (i = 0; i < SDRAM_SIZE_WORDS; i += 2)
    {
        exp0 = seed ^ i ^ (i << 16);
        exp1 = seed ^ (i + 1) ^ ((i + 1) << 16);
        __asm volatile("ldrd %0, %1, [%2]" : "=r"(got0), "=r"(got1) : "r"(ptr) : );
        ptr += 2;

        if (got0 != exp0)
        {
            if (errors == 0) { *err_addr = SDRAM_BASE_ADDRESS + (i * 4); *err_exp = exp0; *err_got = got0; }
            errors++;
        }
        if (got1 != exp1)
        {
            if (errors == 0) { *err_addr = SDRAM_BASE_ADDRESS + ((i + 1) * 4); *err_exp = exp1; *err_got = got1; }
            errors++;
        }
    }
    return errors;
}

/* Full 32MB SDRAM test with CRC32 - stays in flash for cache control */
static void SDRAM_FullTest(uint32_t iteration)
{
    /* Non-volatile pointer - allows caching and optimization */
    uint32_t *sdram = (uint32_t *)SDRAM_BASE_ADDRESS;
    uint32_t start_time, end_time, elapsed_us;
    uint32_t write_crc, read_crc;
    uint32_t mb_per_sec;
    uint32_t seed = iteration * 0x12345678 + 0xDEADBEEF;

    PRINTF("\r\n--- Iteration %d ---\r\n", iteration);

    /* LED toggling is now handled by the 60 Hz timer interrupt */

    /*
     * WRITE PHASE: Fill 32MB with pseudo-random pattern
     * D-cache enabled, writes go through write buffer
     */
    PRINTF("Writing 32MB (cached)...");

    /* Invalidate cache before writing to avoid write-back conflicts */
    SCB_InvalidateDCache();
    __DSB();

    start_time = Timer_GetUs();
    SDRAM_Write32MB(sdram, seed);
    __DSB();
    end_time = Timer_GetUs();
    elapsed_us = end_time - start_time;
    if (elapsed_us == 0) elapsed_us = 1;

    mb_per_sec = (SDRAM_SIZE_BYTES / elapsed_us);
    PRINTF(" done in %d ms (%d MB/s)\r\n", elapsed_us / 1000, mb_per_sec);

    /* Clean cache to ensure all data is in SDRAM */
    SCB_CleanDCache();
    __DSB();

    /*
     * CALCULATE WRITE CRC32 - cached read for speed
     */
    PRINTF("Calculating write CRC32 (cached)...");
    __DSB();

    start_time = Timer_GetUs();
    write_crc = CRC32_Calculate((const uint32_t *)sdram, SDRAM_SIZE_WORDS);
    end_time = Timer_GetUs();
    elapsed_us = end_time - start_time;
    if (elapsed_us == 0) elapsed_us = 1;

    mb_per_sec = (SDRAM_SIZE_BYTES / elapsed_us);
    PRINTF(" CRC=0x%08X (%d ms, %d MB/s)\r\n", write_crc, elapsed_us / 1000, mb_per_sec);

    /*
     * RAW READ BANDWIDTH TEST - cached (realistic framebuffer scenario)
     */
    PRINTF("Raw read 32MB (cached)...");

    /* Invalidate cache to force re-read from SDRAM */
    SCB_InvalidateDCache();
    __DSB();

    start_time = Timer_GetUs();
    (void)SDRAM_RawRead32MB(sdram);
    end_time = Timer_GetUs();
    elapsed_us = end_time - start_time;
    if (elapsed_us == 0) elapsed_us = 1;
    mb_per_sec = (SDRAM_SIZE_BYTES / elapsed_us);
    PRINTF(" done in %d ms (%d MB/s)\r\n", elapsed_us / 1000, mb_per_sec);

    /*
     * READ AND VERIFY PHASE - cached
     */
    PRINTF("Verifying 32MB (cached)...");

    /* Invalidate cache to force re-read from SDRAM for verification */
    SCB_InvalidateDCache();
    __DSB();

    uint32_t errors = 0;
    uint32_t first_error_addr = 0;
    uint32_t first_error_expected = 0;
    uint32_t first_error_got = 0;

    start_time = Timer_GetUs();
    errors = SDRAM_Verify32MB(sdram, seed, &first_error_addr, &first_error_expected, &first_error_got);
    end_time = Timer_GetUs();
    elapsed_us = end_time - start_time;
    if (elapsed_us == 0) elapsed_us = 1;

    mb_per_sec = (SDRAM_SIZE_BYTES / elapsed_us);

    if (errors == 0)
    {
        PRINTF(" PASS (%d ms, %d MB/s)\r\n", elapsed_us / 1000, mb_per_sec);
    }
    else
    {
        PRINTF(" FAIL! %d errors\r\n", errors);
        PRINTF("  First error at 0x%08X: expected 0x%08X, got 0x%08X\r\n",
               first_error_addr, first_error_expected, first_error_got);
    }

    /*
     * CALCULATE READ CRC32 - cached
     */
    PRINTF("CRC32 (cached)...");

    /* Invalidate cache to force fresh read from SDRAM */
    SCB_InvalidateDCache();
    __DSB();

    start_time = Timer_GetUs();
    read_crc = CRC32_Calculate((const uint32_t *)sdram, SDRAM_SIZE_WORDS);
    end_time = Timer_GetUs();
    elapsed_us = end_time - start_time;
    if (elapsed_us == 0) elapsed_us = 1;

    mb_per_sec = (SDRAM_SIZE_BYTES / elapsed_us);
    PRINTF(" CRC=0x%08X (%d ms, %d MB/s)\r\n", read_crc, elapsed_us / 1000, mb_per_sec);

    /* Verify CRCs match */
    if (write_crc == read_crc)
    {
        PRINTF("CRC32 MATCH: 0x%08X\r\n", write_crc);
    }
    else
    {
        PRINTF("CRC32 MISMATCH! Write=0x%08X, Read=0x%08X\r\n", write_crc, read_crc);
    }
}

/*!
 * @brief Main function
 */
int main(void)
{
    /* Define the init structure for the output LED pin*/
    gpio_pin_config_t led_config = {kGPIO_DigitalOutput, 0, kGPIO_NoIntmode};
    uint32_t iteration = 0;
    uint32_t i, start_time, end_time, elapsed_us;

    /* Board pin, clock, debug console init */
    BOARD_ConfigMPU();
    BOARD_InitBootPins();
    BOARD_InitBootClocks();

    /* Configure SEMC clock for SDRAM - maximize speed */
    /* PFD2 = 528 * 18 / 24 = 396 MHz, then /2 = 198 MHz SEMC clock */
    /* IS42S16160J supports up to 166MHz, but often works at higher clocks */
    CLOCK_InitSysPfd(kCLOCK_Pfd2, 24);
    CLOCK_SetMux(kCLOCK_SemcMux, 1);  /* Use PLL2 PFD2 */
    CLOCK_SetDiv(kCLOCK_SemcDiv, 1);  /* Divide by 2 */

    BOARD_InitDebugConsole();

    /* Enable both I-Cache and D-Cache */
    SCB_EnableICache();
    SCB_EnableDCache();

    /* Print header */
    PRINTF("\r\n==============================================\r\n");
    PRINTF(" i.MX RT1060 SDRAM Stress Test\r\n");
    PRINTF(" 32MB Write/Read with CRC32 (PKZIP)\r\n");
    PRINTF("==============================================\r\n");
    PRINTF(" QSPI XIP boot working!\r\n\r\n");

    /* Print clock info */
    PRINTF("CPU Clock:  %d MHz\r\n", CLOCK_GetFreq(kCLOCK_CpuClk) / 1000000);
    PRINTF("AHB Clock:  %d MHz\r\n", CLOCK_GetFreq(kCLOCK_AhbClk) / 1000000);
    PRINTF("SEMC Clock: %d MHz\r\n", CLOCK_GetFreq(kCLOCK_SemcClk) / 1000000);
    PRINTF("Per Clock:  %d MHz\r\n", CLOCK_GetFreq(kCLOCK_PerClk) / 1000000);
    PRINTF("I-Cache:    ENABLED\r\n");
    PRINTF("D-Cache:    ENABLED (toggled for raw vs cached tests)\r\n");

#ifndef ENET_ENABLED
    /* Init output LED GPIO - DISABLED when ENET enabled because GPIO1_IO09 is PHY_RESET */
    GPIO_PinInit(EXAMPLE_LED_GPIO, EXAMPLE_LED_GPIO_PIN, &led_config);
#endif

    /* Initialize timer */
    Timer_Init();
    PRINTF("Timer:      %d ticks/us\r\n", g_timerTicksPerUs);

    /* Build CRC32 lookup table */
    CRC32_BuildTable();
    PRINTF("CRC32:      PKZIP polynomial 0x%08X\r\n", CRC32_POLYNOMIAL);

    /* Initialize SDRAM */
    PRINTF("\r\nInitializing SDRAM...\r\n");
    if (SDRAM_Init() != kStatus_Success)
    {
        PRINTF("SDRAM Init FAILED!\r\n");
        while (1) {}
    }
    PRINTF("SDRAM Init OK - %d MB at 0x%08X\r\n",
           SDRAM_SIZE_BYTES / (1024 * 1024), SDRAM_BASE_ADDRESS);

    /* Configure MPU for SDRAM as cacheable Normal memory */
    PRINTF("Configuring MPU for SDRAM...\r\n");
    SDRAM_ConfigureMPU();
    PRINTF("MPU: SDRAM set to Normal Write-Back cacheable\r\n");

    /* Initialize LCD with SMPTE color bars */
    PRINTF("\r\nInitializing LCD...\r\n");
    LCD_Init();
    LCD_DrawSMPTEBars();
    LCD_SwapBuffers();
    LCD_WaitForSwap();
    PRINTF("LCD: 480x272 RGB565, SMPTE color bars displayed\r\n");

    /* Initialize USB Host for gamepad */
    PRINTF("\r\nInitializing USB Host Gamepad...\r\n");
    Gamepad_Init();

    /* Initialize audio driver for 440 Hz test tone at 44.1 kHz */
    PRINTF("\r\nInitializing Audio...\r\n");
    AudioTestTone_Init();

    if (Audio_Init() == kStatus_Success)
    {
        /* Use 48 kHz - matches the default PLL configuration */
        /* Audio_SetSampleRate(kAudioSampleRate_48000Hz); - already default */

        /* Ring buffer mode: GPT1 timer at 60 Hz fills the ring buffer,
         * DMA pulls from ring buffer continuously.
         * This architecture allows A/V sync - game loop generates audio
         * at frame rate, DMA plays it at sample rate. */
        g_audioTone = AudioTestTone_Get440Hz_48k_16bit();
        g_audioToneLength = TONE_48K_NUM_SAMPLES;  /* 1200 samples = 11 cycles of 440Hz */
        g_audioToneOffset = 0;
        g_audioEnabled = true;

        /* Start 60 Hz timer for LED blinking AND audio buffer management */
        AudioTimer_Init();

        /* Pre-fill ring buffer before starting DMA */
        Audio_TopUpBuffer();
        Audio_TopUpBuffer();
        Audio_TopUpBuffer();
        Audio_TopUpBuffer();

        /* Start DMA-driven playback from ring buffer */
        Audio_Start();

        PRINTF("Audio: 440 Hz tone at 48 kHz, 16-bit stereo\r\n");
        PRINTF("Audio: Ring buffer mode - GPT1 at 60 Hz refills buffer\r\n");
        PRINTF("Audio: %d samples/loop, ~%d samples/frame\r\n",
               g_audioToneLength, Audio_GetSamplesPerFrame());
    }
    else
    {
        PRINTF("Audio Init FAILED - continuing without audio\r\n");
        g_audioEnabled = false;
    }

    /* Initialize SD Card Manager (FATFS with auto mount/unmount) */
    PRINTF("\r\nInitializing SD Card Manager...\r\n");
    SDManager_Init();
    SDManager_PrintStatus();

    /* Initialize Ethernet / LWIP (static IP 10.0.1.1/24) */
    PRINTF("\r\nInitializing Ethernet...\r\n");
    if (Network_Init())
    {
        Network_PrintStatus();

        /* Initialize TCP test server on port 4444 */
        if (TcpTest_Init())
        {
            PRINTF("TCP Test: Server ready on port %d\r\n", TCP_TEST_PORT);
        }
    }
    else
    {
        PRINTF("Network Init FAILED - continuing without network\r\n");
    }

#if ENABLE_RASTER_ROAD
    /* Initialize Raster Road demo */
    PRINTF("\r\nInitializing Raster Road demo...\r\n");
    Road_Init();
    Text_Init();
    Raster_Init(RASTER_MODE_SKY);  /* Twilight sky gradient */
    Sprite_Init();
    TrackMap_Init();
    Billboard_Init();
    Mercator_Init("EPROMFOUNDRY");
    Mercator_SetColor(0xF800);  /* Red balls */
    PRINTF("Raster Road: Ready (480x272 @ 60 FPS target)\r\n");
#endif

    /* CPU speed sanity check - pure register operations */
    PRINTF("\r\nCPU speed test (register ops)...");
    {
        volatile uint32_t dummy = 0;
        register uint32_t a = 0, b = 1, c = 2, d = 3;
        uint32_t loops = 10000000;  /* 10M iterations */

        start_time = Timer_GetUs();
        for (i = 0; i < loops; i++)
        {
            a += b; b += c; c += d; d += a;
            a += b; b += c; c += d; d += a;
            a += b; b += c; c += d; d += a;
            a += b; b += c; c += d; d += a;
        }
        end_time = Timer_GetUs();
        dummy = a + b + c + d;  /* Prevent optimization */
        (void)dummy;

        elapsed_us = end_time - start_time;
        /* 10M loops * 16 ops = 160M ops */
        PRINTF(" 160M ops in %d us (%d MOPS)\r\n", elapsed_us, 160000000 / elapsed_us);
    }

    /* Main loop - emulator style:
     * 1. Draw to back buffer (the "frame" being prepared)
     * 2. Do work (SDRAM test simulates emulation/game logic)
     * 3. Swap buffers (present frame, wait for VSYNC)
     *
     * LCD DMA runs continuously at 60Hz from front buffer.
     * Main loop can take as long as it wants - LCD keeps refreshing.
     */
    PRINTF("\r\nStarting main loop...\r\n");
    PRINTF("LCD: DMA refreshing at 60Hz from front buffer\r\n");
#ifndef ENET_ENABLED
    PRINTF("LED: 500ms blink via 60 Hz timer\r\n");
#else
    PRINTF("LED: Disabled (GPIO1_IO09 used for PHY_RESET)\r\n");
#endif
    PRINTF("\r\n");

    /* Initialize FPS tracking */
    g_lastFpsTime = Timer_GetUs();

    while (1)
    {
        /* Process USB Host gamepad events */
        Gamepad_Task();

        /* Process SD card insert/remove events */
        SDManager_Task();

        /* Process network events (LWIP timeouts, packet RX) */
        Network_Task();

#if ENABLE_RASTER_ROAD
        /* Update game state */
        Road_Update();
        Raster_Update();
        int horizon_y = Road_GetHorizonY();
        int32_t parallax = Road_GetParallax();
        Sprite_Update(horizon_y, parallax);
        Mercator_Update();

        /* Render to back buffer (back to front order) */
        uint16_t *fb = LCD_GetBackBuffer();
        Road_Render(fb);       /* Sky gradient + road */
        Mercator_Render(fb);   /* 3D rotating text sphere */
        Sprite_Render(fb);     /* Balls (background) */
        Billboard_Render(fb, Road_GetPosition(), horizon_y);  /* Billboards (foreground) */

        /* Overlays */
        TrackMap_Render(fb, Road_GetSegment());

        /* Scrolling marquee at bottom */
        Text_RenderMarquee16(fb, g_marquee_text, g_marquee_scroll,
                             LCD_HEIGHT - 18, 0, 0xFFFF);

        /* FPS/MPH text overlays - render LAST to avoid being overwritten */
        Text_FPS_Update(Timer_GetUs() / 1000);
        Text_RenderFPS16(fb, 0xFFFF);
        Text_RenderMPH16(fb, Road_GetSpeedMPH(), 0xFFFF);

        g_marquee_scroll += 2;

        /* Present the frame - swap buffers on next VSYNC */
        LCD_SwapBuffers();
        LCD_WaitForSwap();
        g_frameCount++;

        /* FPS tracking to console - disable to avoid cache/timing disruption */
#ifdef ENABLE_FPS_UART_OUTPUT
        uint32_t now = Timer_GetUs();
        if (now - g_lastFpsTime >= 1000000) {
            g_currentFps = g_frameCount;
            PRINTF("Raster Road FPS: %d (segment: %d)\r\n", g_currentFps, Road_GetSegment());
            g_frameCount = 0;
            g_lastFpsTime = now;
        }
#endif
#elif ENABLE_LCD_FRAMES
        /* Draw to back buffer - this is what an emulator would do */
        uint16_t *fb = LCD_GetBackBuffer();
        uint16_t color = (g_frameCount & 0x3F) << 5;  /* Varying green */

        /* Fill top bar with frame-varying color to show activity */
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < LCD_WIDTH; x++) {
                fb[y * LCD_WIDTH + x] = color;
            }
        }

        /* Present the frame - swap buffers on next VSYNC */
        LCD_SwapBuffers();
        LCD_WaitForSwap();
        g_frameCount++;

        /* FPS tracking - this measures main loop rate, not LCD refresh */
        uint32_t now = Timer_GetUs();
        if (now - g_lastFpsTime >= 1000000) {
            g_currentFps = g_frameCount;
            PRINTF("FPS: %d (LCD DMA: 60Hz)\r\n", g_currentFps);
            g_frameCount = 0;
            g_lastFpsTime = now;
        }
#endif

#if ENABLE_SDRAM_TEST
        /* Simulate heavy work (emulation, game logic, etc.)
         * LCD DMA keeps running - display stays at 60Hz!
         */
        SDRAM_FullTest(iteration++);
#endif
    }
}
