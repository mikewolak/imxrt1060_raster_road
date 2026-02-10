/**
 * road.h - Pole Position Style Road Rendering
 *
 * Pseudo-3D road rendering with curves and hills.
 * Ported from STM32H7 to i.MX RT1060-EVK (480x272 RGB565)
 */

#ifndef ROAD_H
#define ROAD_H

#include <stdint.h>

/* Road geometry constants - scaled for 480x272 */
#define ROAD_HORIZON_Y    153   /* Y where road vanishes (340 * 272/480) */
#define ROAD_BOTTOM_Y     272   /* Bottom of screen */
#define ROAD_CENTER_X     240   /* Vanishing point X (center of 480) */
#define ROAD_HALF_WIDTH   180   /* Half-width at bottom (300 * 480/800) */

/* Track configuration */
#define TRACK_LENGTH      200   /* Number of track segments */

/* Road state getters (for external use) */
extern int32_t g_horizon_parallax;   /* Curve offset for horizon objects */
extern int32_t g_horizon_elevation;  /* Hill offset for horizon objects */

/**
 * Initialize road system
 */
void Road_Init(void);

/**
 * Update road position (call each frame)
 */
void Road_Update(void);

/**
 * Render road into framebuffer
 * @param fb  Pointer to framebuffer (480x272, RGB565 format)
 */
void Road_Render(uint16_t *fb);

/**
 * Get current horizon Y position (affected by hills)
 */
int Road_GetHorizonY(void);

/**
 * Get current horizon parallax offset (affected by curves)
 */
int32_t Road_GetParallax(void);

/**
 * Get current horizon elevation offset (affected by hills)
 */
int32_t Road_GetElevation(void);

/**
 * Get current curve direction (-2 to +2, negative=left, positive=right)
 */
int32_t Road_GetCurve(void);

/**
 * Get current speed in MPH
 */
int Road_GetSpeedMPH(void);

/**
 * Set speed in MPH (will be converted to internal units)
 */
void Road_SetSpeedMPH(int mph);

/**
 * Get current track segment (0 to TRACK_LENGTH-1)
 */
int Road_GetSegment(void);

/**
 * Get road center X position at a given screen Y
 * Used by billboard system to follow road curves
 */
int Road_GetCenterX(int screen_y);

/**
 * Get current road position (Q16.16 fixed point)
 */
int32_t Road_GetPosition(void);

#endif /* ROAD_H */
