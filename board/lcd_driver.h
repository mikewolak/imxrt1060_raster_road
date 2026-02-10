/*
 * LCD Driver for MIMXRT1060-EVK
 * Double-buffered DMA-driven display using eLCDIF
 * Panel: RK043FN02H-CT (480x272, RGB565)
 */

#ifndef _LCD_DRIVER_H_
#define _LCD_DRIVER_H_

#include "fsl_common.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Display resolution */
#define LCD_WIDTH   480
#define LCD_HEIGHT  272

/* Pixel format - using RGB565 for efficiency */
#define LCD_BPP     16
#define LCD_BYTES_PER_PIXEL  2

/* Framebuffer size */
#define LCD_FB_SIZE_BYTES  (LCD_WIDTH * LCD_HEIGHT * LCD_BYTES_PER_PIXEL)

/* RGB565 color macros */
#define RGB565(r, g, b)  ((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3))

/* Standard colors in RGB565 */
#define LCD_COLOR_BLACK     RGB565(0, 0, 0)
#define LCD_COLOR_WHITE     RGB565(255, 255, 255)
#define LCD_COLOR_RED       RGB565(255, 0, 0)
#define LCD_COLOR_GREEN     RGB565(0, 255, 0)
#define LCD_COLOR_BLUE      RGB565(0, 0, 255)
#define LCD_COLOR_YELLOW    RGB565(255, 255, 0)
#define LCD_COLOR_CYAN      RGB565(0, 255, 255)
#define LCD_COLOR_MAGENTA   RGB565(255, 0, 255)

/* SMPTE color bar colors (100% intensity) */
#define SMPTE_WHITE         RGB565(255, 255, 255)
#define SMPTE_YELLOW        RGB565(255, 255, 0)
#define SMPTE_CYAN          RGB565(0, 255, 255)
#define SMPTE_GREEN         RGB565(0, 255, 0)
#define SMPTE_MAGENTA       RGB565(255, 0, 255)
#define SMPTE_RED           RGB565(255, 0, 0)
#define SMPTE_BLUE          RGB565(0, 0, 255)
#define SMPTE_BLACK         RGB565(0, 0, 0)

/* SMPTE 75% intensity colors */
#define SMPTE_75_WHITE      RGB565(191, 191, 191)
#define SMPTE_75_YELLOW     RGB565(191, 191, 0)
#define SMPTE_75_CYAN       RGB565(0, 191, 191)
#define SMPTE_75_GREEN      RGB565(0, 191, 0)
#define SMPTE_75_MAGENTA    RGB565(191, 0, 191)
#define SMPTE_75_RED        RGB565(191, 0, 0)
#define SMPTE_75_BLUE       RGB565(0, 0, 191)

/*******************************************************************************
 * API
 ******************************************************************************/

#ifdef __cplusplus
extern "C" {
#endif

/*!
 * @brief Initialize the LCD driver and eLCDIF peripheral.
 *
 * Sets up pixel clock, GPIO for backlight, and starts the eLCDIF
 * with double-buffered framebuffers in SDRAM.
 */
void LCD_Init(void);

/*!
 * @brief Get pointer to the back buffer for drawing.
 *
 * Draw to this buffer, then call LCD_SwapBuffers() to display.
 * @return Pointer to the back buffer (RGB565 format).
 */
uint16_t *LCD_GetBackBuffer(void);

/*!
 * @brief Get pointer to the front buffer (currently displayed).
 * @return Pointer to the front buffer.
 */
uint16_t *LCD_GetFrontBuffer(void);

/*!
 * @brief Swap front and back buffers on next VSYNC.
 *
 * This is non-blocking. The actual swap occurs on the next
 * vertical blank interrupt.
 */
void LCD_SwapBuffers(void);

/*!
 * @brief Wait for the buffer swap to complete.
 *
 * Blocks until the VSYNC occurs and buffers are swapped.
 */
void LCD_WaitForSwap(void);

/*!
 * @brief Check if a buffer swap is pending.
 * @return true if swap is pending, false otherwise.
 */
bool LCD_IsSwapPending(void);

/*!
 * @brief Fill the back buffer with a solid color.
 * @param color RGB565 color value.
 */
void LCD_FillScreen(uint16_t color);

/*!
 * @brief Draw SMPTE color bars to the back buffer.
 *
 * Standard 7-bar pattern: White, Yellow, Cyan, Green, Magenta, Red, Blue
 */
void LCD_DrawSMPTEBars(void);

/*!
 * @brief Set a pixel in the back buffer.
 * @param x X coordinate (0 to LCD_WIDTH-1)
 * @param y Y coordinate (0 to LCD_HEIGHT-1)
 * @param color RGB565 color value
 */
static inline void LCD_SetPixel(uint16_t *buffer, int x, int y, uint16_t color)
{
    if (x >= 0 && x < LCD_WIDTH && y >= 0 && y < LCD_HEIGHT) {
        buffer[y * LCD_WIDTH + x] = color;
    }
}

/*!
 * @brief Enable/disable backlight.
 * @param enable true to turn on, false to turn off.
 */
void LCD_SetBacklight(bool enable);

#ifdef __cplusplus
}
#endif

#endif /* _LCD_DRIVER_H_ */
