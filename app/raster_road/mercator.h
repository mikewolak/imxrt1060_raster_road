/**
 * mercator.h - 3D Rotating Mercator Text
 *
 * Text wrapped on an invisible sphere using Mercator projection.
 * Each character pixel becomes a ball on the sphere surface.
 *
 * Ported from STM32H7 (800x480 L8) to i.MX RT1060 (480x272 RGB565)
 */

#ifndef MERCATOR_H
#define MERCATOR_H

#include <stdint.h>

/* Mercator configuration - scaled for 480x272 */
#define MERCATOR_CENTER_X   240     /* Screen center X (480/2) */
#define MERCATOR_CENTER_Y   100     /* Screen center Y (scaled from 176) */
#define MERCATOR_RADIUS     150     /* Sphere radius (scaled from 250) */

/**
 * Initialize mercator system with text string
 * Samples the text using IBM 8x8 font and creates sphere points
 *
 * @param text  Null-terminated text string to display
 */
void Mercator_Init(const char *text);

/**
 * Update mercator rotation (call each frame)
 */
void Mercator_Update(void);

/**
 * Render mercator balls into framebuffer
 * Uses RGB565 colors with depth-based shading
 *
 * @param fb  Pointer to framebuffer (RGB565 format)
 */
void Mercator_Render(uint16_t *fb);

/**
 * Set rotation speed
 * @param speed  Rotation speed (-127 to 127, negative = reverse)
 */
void Mercator_SetSpeed(int8_t speed);

/**
 * Set center position
 */
void Mercator_SetCenter(int x, int y);

/**
 * Set radius
 */
void Mercator_SetRadius(int radius);

/**
 * Set ball color (RGB565)
 */
void Mercator_SetColor(uint16_t color);

#endif /* MERCATOR_H */
