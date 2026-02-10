/**
 * trackmap.h - Mini Track Map Display for RGB565
 * Ported from STM32H7 to i.MX RT1060
 */

#ifndef TRACKMAP_H
#define TRACKMAP_H

#include <stdint.h>

/**
 * Initialize track map
 */
void TrackMap_Init(void);

/**
 * Render track map to RGB565 framebuffer
 * @param fb      Framebuffer pointer (RGB565)
 * @param segment Current track segment (0-199)
 */
void TrackMap_Render(uint16_t *fb, int segment);

#endif /* TRACKMAP_H */
