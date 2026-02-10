/**
 * sprite.h - Sprite System for RGB565
 * Ported from STM32H7 L8 to i.MX RT1060 RGB565
 */

#ifndef SPRITE_H
#define SPRITE_H

#include <stdint.h>

/* Sprite limits - reduced for 480x272 */
#define NUM_ACTIVE_SPRITES  32
#define NUM_BALL_COLORS     8

/**
 * Initialize sprite system with bouncing balls
 */
void Sprite_Init(void);

/**
 * Update sprite positions with physics
 * @param floor_y         Dynamic floor Y position (horizon)
 * @param horizon_parallax Road curve influence (-/+ pixels)
 */
void Sprite_Update(int floor_y, int32_t horizon_parallax);

/**
 * Render all sprites into RGB565 framebuffer
 * Note: Does NOT clear the buffer - renders over existing content
 * @param fb  Pointer to RGB565 framebuffer
 */
void Sprite_Render(uint16_t *fb);

#endif /* SPRITE_H */
