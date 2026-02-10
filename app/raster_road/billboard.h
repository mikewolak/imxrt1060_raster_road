/**
 * billboard.h - Billboarded sprite rendering for RGB565
 * Ported from STM32H7 L8 to i.MX RT1060
 */

#ifndef BILLBOARD_H
#define BILLBOARD_H

#include <stdint.h>

/**
 * Initialize billboard system (convert CLUT to RGB565)
 */
void Billboard_Init(void);

/**
 * Render all billboards for current road position
 *
 * @param fb           Framebuffer to render to (RGB565)
 * @param road_pos     Current road position (Q16.16 fixed point)
 * @param horizon_y    Y coordinate of horizon line
 */
void Billboard_Render(uint16_t *fb, int32_t road_pos, int horizon_y);

#endif /* BILLBOARD_H */
