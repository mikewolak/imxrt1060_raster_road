/*
 * Mandelbrot Set Renderer with Auto-Zoom Animation
 * Ported from STM32H7 to i.MX RT1060-EVK
 *
 * Optimized for 480x272 LCD at 60 FPS
 */

#ifndef MANDELBROT_H
#define MANDELBROT_H

#include <stdint.h>

/*
 * Initialize Mandelbrot renderer
 * Sets up initial zoom level and center point
 */
void Mandelbrot_Init(void);

/*
 * Render one frame of the Mandelbrot set
 * Automatically updates zoom level for animation
 *
 * @param buffer: Framebuffer to render into (480x272 RGB565)
 */
void Mandelbrot_Render(uint16_t* buffer);

/*
 * Get current zoom level (for display/debugging)
 * @return: Current zoom multiplier
 */
float Mandelbrot_GetZoom(void);

/*
 * Get current frame number
 * @return: Frame counter (increments on zoom reset)
 */
uint32_t Mandelbrot_GetFrame(void);

#endif /* MANDELBROT_H */
