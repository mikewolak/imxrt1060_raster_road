/*
 * LCD Driver for MIMXRT1060-EVK
 * Double-buffered DMA-driven display using eLCDIF
 * Panel: RK043FN02H-CT (480x272, RGB565)
 */

#include "lcd_driver.h"
#include "fsl_elcdif.h"
#include "fsl_gpio.h"
#include "fsl_clock.h"
#include "fsl_iomuxc.h"
#include "fsl_cache.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* eLCDIF timing for RK043FN02H-CT (480x272 @ 60Hz) */
#define APP_HSW   41   /* Horizontal sync width */
#define APP_HFP   4    /* Horizontal front porch */
#define APP_HBP   8    /* Horizontal back porch */
#define APP_VSW   10   /* Vertical sync width */
#define APP_VFP   4    /* Vertical front porch */
#define APP_VBP   2    /* Vertical back porch */

/* Signal polarity */
#define APP_POL_FLAGS \
    (kELCDIF_DataEnableActiveHigh | kELCDIF_VsyncActiveLow | \
     kELCDIF_HsyncActiveLow | kELCDIF_DriveDataOnRisingClkEdge)

/* Backlight GPIO - GPIO2_IO31 (GPIO_B1_15) */
#define LCD_BL_GPIO     GPIO2
#define LCD_BL_GPIO_PIN 31

/* DISP GPIO - active high for normal operation */
#define LCD_DISP_GPIO     GPIO1
#define LCD_DISP_GPIO_PIN 2

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* Framebuffer addresses from linker script */
extern uint32_t __LCD_FB0_ADDR;
extern uint32_t __LCD_FB1_ADDR;

/* Framebuffer pointers */
static uint16_t *s_frameBuffer[2];

/* Current buffer indices */
static volatile uint8_t s_frontBufferIdx = 0;
static volatile uint8_t s_backBufferIdx = 1;

/* Buffer swap state */
static volatile bool s_swapPending = false;
static volatile bool s_frameDone = false;

/*******************************************************************************
 * Code
 ******************************************************************************/

/* LCDIF interrupt handler */
void LCDIF_IRQHandler(void)
{
    uint32_t status = ELCDIF_GetInterruptStatus(LCDIF);
    ELCDIF_ClearInterruptStatus(LCDIF, status);

    if (status & kELCDIF_CurFrameDone) {
        s_frameDone = true;

        /* If swap is pending, update the buffer address */
        if (s_swapPending) {
            /* Swap indices */
            uint8_t temp = s_frontBufferIdx;
            s_frontBufferIdx = s_backBufferIdx;
            s_backBufferIdx = temp;

            /* Set new front buffer address for immediate effect.
             * Must set both CUR_BUF and NEXT_BUF - using only SetNextBufferAddr()
             * caused a one-frame delay where overlays would flicker/disappear. */
            LCDIF->CUR_BUF = (uint32_t)s_frameBuffer[s_frontBufferIdx];
            LCDIF->NEXT_BUF = (uint32_t)s_frameBuffer[s_frontBufferIdx];

            s_swapPending = false;
        }
    }

    __DSB();
}

/* Initialize Video PLL for ~9.3 MHz pixel clock */
static void LCD_InitPixelClock(void)
{
    /*
     * Target pixel clock for 60Hz:
     * (480 + 41 + 4 + 8) * (272 + 10 + 4 + 2) * 60 = 9.2 MHz
     *
     * Video PLL: OSC24M * (loopDivider + numerator/denominator) / postDivider
     * 24 * 31 / 8 = 93 MHz
     * Then divided by 10 (LcdifPreDiv=4, LcdifDiv=1 gives /10) = 9.3 MHz
     */
    clock_video_pll_config_t pllConfig = {
        .loopDivider = 31,
        .postDivider = 8,
        .numerator   = 0,
        .denominator = 0,
    };

    CLOCK_InitVideoPll(&pllConfig);

    /* Select Video PLL as LCDIF clock source */
    CLOCK_SetMux(kCLOCK_LcdifPreMux, 2);  /* 010 = PLL5 (Video PLL) */

    /* Dividers: PreDiv=5 (divide by 5), Div=2 (divide by 2) = /10 total */
    CLOCK_SetDiv(kCLOCK_LcdifPreDiv, 4);  /* Divide by 5 */
    CLOCK_SetDiv(kCLOCK_LcdifDiv, 1);     /* Divide by 2 */
}

/* Initialize LCD GPIO pins */
static void LCD_InitGPIO(void)
{
    gpio_pin_config_t gpioConfig = {
        .direction = kGPIO_DigitalOutput,
        .outputLogic = 0,
        .interruptMode = kGPIO_NoIntmode,
    };

    /* Backlight - start OFF */
    GPIO_PinInit(LCD_BL_GPIO, LCD_BL_GPIO_PIN, &gpioConfig);

    /* DISP pin - active high for normal mode */
    gpioConfig.outputLogic = 1;
    GPIO_PinInit(LCD_DISP_GPIO, LCD_DISP_GPIO_PIN, &gpioConfig);
}

/* Initialize LCD pin mux for eLCDIF */
static void LCD_InitPinMux(void)
{
    /* LCD data pins - GPIO_B0_04 to GPIO_B0_15, GPIO_B1_00 to GPIO_B1_11 */
    /* These should already be configured in pin_mux.c, but we ensure it here */

    /* Configure all LCD data pins for high drive strength */
    uint32_t pinConfig = IOMUXC_SW_PAD_CTL_PAD_DSE(7) |  /* High drive strength */
                         IOMUXC_SW_PAD_CTL_PAD_SPEED(2) | /* Medium speed */
                         IOMUXC_SW_PAD_CTL_PAD_SRE(0);    /* Slow slew rate */

    /* Control pins already set up in pin_mux.c */
    (void)pinConfig;
}

void LCD_Init(void)
{
    /* Get framebuffer addresses from linker */
    s_frameBuffer[0] = (uint16_t *)&__LCD_FB0_ADDR;
    s_frameBuffer[1] = (uint16_t *)&__LCD_FB1_ADDR;

    /* Clear both framebuffers */
    memset(s_frameBuffer[0], 0, LCD_FB_SIZE_BYTES);
    memset(s_frameBuffer[1], 0, LCD_FB_SIZE_BYTES);

    /* Ensure cache coherency */
    DCACHE_CleanInvalidateByRange((uint32_t)s_frameBuffer[0], LCD_FB_SIZE_BYTES);
    DCACHE_CleanInvalidateByRange((uint32_t)s_frameBuffer[1], LCD_FB_SIZE_BYTES);

    /* Initialize clocks */
    LCD_InitPixelClock();

    /* Initialize GPIO */
    LCD_InitGPIO();

    /* Initialize pin mux */
    LCD_InitPinMux();

    /* Configure eLCDIF */
    elcdif_rgb_mode_config_t lcdConfig = {
        .panelWidth    = LCD_WIDTH,
        .panelHeight   = LCD_HEIGHT,
        .hsw           = APP_HSW,
        .hfp           = APP_HFP,
        .hbp           = APP_HBP,
        .vsw           = APP_VSW,
        .vfp           = APP_VFP,
        .vbp           = APP_VBP,
        .polarityFlags = APP_POL_FLAGS,
        .bufferAddr    = (uint32_t)s_frameBuffer[s_frontBufferIdx],
        .pixelFormat   = kELCDIF_PixelFormatRGB565,
        .dataBus       = kELCDIF_DataBus16Bit,
    };

    ELCDIF_RgbModeInit(LCDIF, &lcdConfig);

    /* Enable frame done interrupt */
    ELCDIF_EnableInterrupts(LCDIF, kELCDIF_CurFrameDoneInterruptEnable);
    EnableIRQ(LCDIF_IRQn);

    /* Start the display */
    ELCDIF_RgbModeStart(LCDIF);

    /* Turn on backlight after display is running */
    LCD_SetBacklight(true);
}

uint16_t *LCD_GetBackBuffer(void)
{
    return s_frameBuffer[s_backBufferIdx];
}

uint16_t *LCD_GetFrontBuffer(void)
{
    return s_frameBuffer[s_frontBufferIdx];
}

void LCD_SwapBuffers(void)
{
    /* Flush the back buffer from cache to SDRAM before swap */
    DCACHE_CleanByRange((uint32_t)s_frameBuffer[s_backBufferIdx], LCD_FB_SIZE_BYTES);

    /* Request swap on next VSYNC */
    s_frameDone = false;
    s_swapPending = true;
}

void LCD_WaitForSwap(void)
{
    while (s_swapPending) {
        __WFI();
    }

    /* Note: Removed DCACHE_InvalidateByRange - not needed since we fully
     * overwrite the back buffer each frame and clean before swap.
     * The invalidate was causing cache coherency issues with text rendering. */
}

bool LCD_IsSwapPending(void)
{
    return s_swapPending;
}

void LCD_FillScreen(uint16_t color)
{
    uint16_t *buffer = LCD_GetBackBuffer();
    uint32_t totalPixels = LCD_WIDTH * LCD_HEIGHT;

    /* Use 32-bit writes for speed */
    uint32_t color32 = (uint32_t)color | ((uint32_t)color << 16);
    uint32_t *buf32 = (uint32_t *)buffer;
    uint32_t count32 = totalPixels / 2;

    for (uint32_t i = 0; i < count32; i++) {
        buf32[i] = color32;
    }
}

void LCD_DrawSMPTEBars(void)
{
    uint16_t *buffer = LCD_GetBackBuffer();

    /* SMPTE color bars: 7 equal-width vertical bars
     * Order: White, Yellow, Cyan, Green, Magenta, Red, Blue
     */
    static const uint16_t smpteColors[7] = {
        SMPTE_75_WHITE,
        SMPTE_75_YELLOW,
        SMPTE_75_CYAN,
        SMPTE_75_GREEN,
        SMPTE_75_MAGENTA,
        SMPTE_75_RED,
        SMPTE_75_BLUE,
    };

    /* Calculate bar width (480 / 7 = 68.57, use 68 with remainder to last bar) */
    int barWidth = LCD_WIDTH / 7;

    for (int y = 0; y < LCD_HEIGHT; y++) {
        uint16_t *row = &buffer[y * LCD_WIDTH];
        int x = 0;

        for (int bar = 0; bar < 7; bar++) {
            int endX = (bar == 6) ? LCD_WIDTH : (bar + 1) * barWidth;
            uint16_t color = smpteColors[bar];

            while (x < endX) {
                row[x++] = color;
            }
        }
    }
}

void LCD_SetBacklight(bool enable)
{
    GPIO_PinWrite(LCD_BL_GPIO, LCD_BL_GPIO_PIN, enable ? 1 : 0);
}
