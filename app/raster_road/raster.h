/**
 * raster.h - Sky Gradient and Raster Bar Effects
 * Software rendering for i.MX RT1060 RGB565
 */

#ifndef RASTER_H
#define RASTER_H

#include <stdint.h>

/* Raster modes */
#define RASTER_MODE_SKY     0   /* Twilight sky gradient */
#define RASTER_MODE_BARS    1   /* Classic raster bars */

/**
 * Initialize raster system
 */
void Raster_Init(int mode);

/**
 * Set raster mode
 */
void Raster_SetMode(int mode);

/**
 * Update raster animation (call once per frame)
 */
void Raster_Update(void);

/**
 * Get current raster offset (for synchronization)
 */
uint32_t Raster_GetOffset(void);

/**
 * Render sky/raster effect to framebuffer
 * Fills from y=0 to horizon_y with gradient or raster bars
 *
 * @param fb         RGB565 framebuffer
 * @param horizon_y  Y coordinate of horizon line
 */
void Raster_Render(uint16_t *fb, int horizon_y);

/**
 * Get RGB565 color for a specific scanline
 * Used by other renderers that need sky color
 */
uint16_t Raster_GetColorRGB565(int scanline, int horizon_y);

#endif /* RASTER_H */
