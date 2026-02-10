/**
 * text.h - Text Rendering for RGB565
 * Ported from STM32H7 L8 to i.MX RT1060 RGB565
 */

#ifndef TEXT_H
#define TEXT_H

#include <stdint.h>

/**
 * Initialize text system
 */
void Text_Init(void);

/**
 * Render a string at given position (16x16 font)
 * @param fb       RGB565 framebuffer
 * @param str      Null-terminated string
 * @param x_pos    X position
 * @param y_pos    Y position
 * @param color    RGB565 color
 */
void Text_Render16(uint16_t *fb, const char *str, int x_pos, int y_pos, uint16_t color);

/**
 * Render scrolling marquee text (16x16 font)
 */
void Text_RenderMarquee16(uint16_t *fb, const char *text, int32_t scroll_x,
                          int y_pos, int y_offset, uint16_t color);

/**
 * Calculate total pixel width of text string (16x16 font)
 */
int Text_GetWidth16(const char *text);

/**
 * Update FPS measurement - call once per frame
 */
void Text_FPS_Update(uint32_t current_tick_ms);

/**
 * Render FPS counter in top-right corner
 */
void Text_RenderFPS16(uint16_t *fb, uint16_t color);

/**
 * Render MPH counter
 */
void Text_RenderMPH16(uint16_t *fb, int mph, uint16_t color);

/**
 * Get current FPS as integer hundredths (6003 = 60.03 FPS)
 */
uint32_t Text_GetFPS_Hundredths(void);

#endif /* TEXT_H */
