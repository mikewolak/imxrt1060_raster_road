/**
 * billboard.c - Billboarded sprite rendering for RGB565
 * Ported from STM32H7 L8 to i.MX RT1060 (480x272)
 */

#include "billboard.h"
#include "billboard_data.h"
#include "lcd_driver.h"
#include "road.h"

/* Billboard spacing in world Z units (same scale as road) */
#define BILLBOARD_SPACING    (50 << 8)  /* Every 50 world units in Q8.8 */

/* Camera height - MUST match road.c exactly */
#define CAMERA_HEIGHT_FP  (150 << 8)

/* Max billboards visible at once */
#define MAX_BILLBOARDS  6

/* Pre-converted RGB565 CLUT */
static uint16_t billboard_clut_rgb565[BILLBOARD_COLORS];

/* Row cache for fast random access during scaling */
static uint16_t row_cache_rgb565[BILLBOARD_WIDTH];

/**
 * Convert RGB888 to RGB565
 */
static inline uint16_t rgb888_to_rgb565(uint32_t rgb888)
{
    uint8_t r = (rgb888 >> 16) & 0xFF;
    uint8_t g = (rgb888 >> 8) & 0xFF;
    uint8_t b = rgb888 & 0xFF;
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}

/**
 * Initialize billboard system - convert CLUT to RGB565
 */
void Billboard_Init(void)
{
    for (int i = 0; i < BILLBOARD_COLORS; i++) {
        billboard_clut_rgb565[i] = rgb888_to_rgb565(billboard_clut[i]);
    }
}

/**
 * Draw a complete billboard sprite at given screen position
 */
static void draw_billboard(uint16_t *fb, int center_x, int bottom_y, int scale)
{
    if (scale < 8) return;
    if (scale > 400) scale = 400;

    int dest_width = (BILLBOARD_WIDTH * scale) >> 8;
    int dest_height = (BILLBOARD_HEIGHT * scale) >> 8;

    if (dest_width < 2 || dest_height < 2) return;

    int dest_x = center_x - (dest_width >> 1);
    int dest_y = bottom_y - dest_height;  /* Grow upward from bottom */

    /* Clip check */
    if (dest_x + dest_width < 0 || dest_x >= LCD_WIDTH) return;
    if (dest_y >= LCD_HEIGHT || bottom_y < 0) return;

    /* Scaling step sizes */
    int src_step_x = (BILLBOARD_WIDTH << 8) / dest_width;
    int src_step_y = (BILLBOARD_HEIGHT << 8) / dest_height;

    /* Pre-compute X clipping */
    int start_x = dest_x;
    int end_x = dest_x + dest_width;
    int src_x_start = 0;

    if (start_x < 0) {
        src_x_start = (-start_x) * src_step_x;
        start_x = 0;
    }
    if (end_x > LCD_WIDTH) end_x = LCD_WIDTH;
    if (start_x >= end_x) return;

    /* Pre-compute Y clipping */
    int dy_start = 0;
    int dy_end = dest_height;

    if (dest_y < 0) {
        dy_start = -dest_y;
    }
    if (dest_y + dest_height > LCD_HEIGHT) {
        dy_end = LCD_HEIGHT - dest_y;
    }
    if (dy_start >= dy_end) return;

    /* Render visible rows */
    int last_src_y = -1;
    for (int dy = dy_start; dy < dy_end; dy++) {
        int y = dest_y + dy;

        int src_y = (dy * src_step_y) >> 8;
        if (src_y >= BILLBOARD_HEIGHT) src_y = BILLBOARD_HEIGHT - 1;

        /* Cache source row converted to RGB565 when it changes */
        if (src_y != last_src_y) {
            const uint8_t *src_row = &billboard_pixels[src_y * BILLBOARD_WIDTH];
            for (int i = 0; i < BILLBOARD_WIDTH; i++) {
                /* Pixel value is pre-offset by 128, so subtract to get CLUT index */
                int clut_idx = src_row[i] - 128;
                if (clut_idx < 0) clut_idx = 0;
                if (clut_idx >= BILLBOARD_COLORS) clut_idx = BILLBOARD_COLORS - 1;
                row_cache_rgb565[i] = billboard_clut_rgb565[clut_idx];
            }
            last_src_y = src_y;
        }

        uint16_t *dest_row = &fb[y * LCD_WIDTH];
        int src_x_fp = src_x_start;

        for (int x = start_x; x < end_x; x++) {
            int sx = src_x_fp >> 8;
            if (sx >= BILLBOARD_WIDTH) sx = BILLBOARD_WIDTH - 1;

            /* Skip transparent pixels (CLUT index 1 = 0xF8F7F6 is background) */
            uint16_t color = row_cache_rgb565[sx];
            if (color != billboard_clut_rgb565[1]) {
                dest_row[x] = color;
            }
            src_x_fp += src_step_x;
        }
    }
}

/**
 * Render billboards - find base positions using road Z formula
 */
void Billboard_Render(uint16_t *fb, int32_t road_pos_q16, int horizon_y)
{
    int32_t road_pos = road_pos_q16 >> 8;  /* Q8.8 */

    int road_height = LCD_HEIGHT - horizon_y;
    if (road_height <= 0) return;

    /* Find which billboards are visible by scanning Z range */
    int32_t near_z = CAMERA_HEIGHT_FP / road_height;
    int32_t far_z = CAMERA_HEIGHT_FP;

    /* World Z range visible */
    int32_t world_z_near = road_pos + near_z;
    int32_t world_z_far = road_pos + far_z;

    /* Find billboard indices in visible range */
    int32_t first_bb_idx = world_z_near / BILLBOARD_SPACING;
    int32_t last_bb_idx = world_z_far / BILLBOARD_SPACING;

    /* Limit to MAX_BILLBOARDS to avoid overdraw */
    if (last_bb_idx - first_bb_idx > MAX_BILLBOARDS) {
        first_bb_idx = last_bb_idx - MAX_BILLBOARDS;
    }

    /* Render from far to near (painter's algorithm) */
    int billboards_drawn = 0;
    for (int32_t bb_idx = last_bb_idx; bb_idx > first_bb_idx; bb_idx--) {
        int32_t bb_z = bb_idx * BILLBOARD_SPACING;

        /* Distance from player to billboard base */
        int32_t Z = bb_z - road_pos;
        if (Z <= 0) continue;

        /* Convert Z to screen_dist */
        int32_t screen_dist = CAMERA_HEIGHT_FP / Z;
        if (screen_dist <= 0) continue;
        if (screen_dist >= road_height) continue;

        /* Screen Y of billboard base */
        int bottom_y = horizon_y + screen_dist;
        if (bottom_y <= horizon_y) continue;
        if (bottom_y >= LCD_HEIGHT) continue;

        /* Scale based on screen distance - scaled for 480x272 */
        int scale = (screen_dist * 256 * 60) / (road_height * 100);  /* 60% size */
        if (scale < 8) continue;

        /* Get road center X at billboard base */
        int road_center = Road_GetCenterX(bottom_y);

        /* Road half-width at this scanline */
        int half_width = (ROAD_HALF_WIDTH * screen_dist * 256) / CAMERA_HEIGHT_FP;

        /* Alternate sides based on billboard index */
        int side = (bb_idx & 1) ? 1 : -1;
        int scaled_width = (BILLBOARD_WIDTH * scale) >> 8;
        int offset = half_width + (scaled_width >> 1) + 12;  /* Scaled offset */
        int center_x = road_center + (side * offset);

        /* Skip if completely off screen horizontally */
        if (center_x + scaled_width < 0 || center_x - scaled_width >= LCD_WIDTH) continue;

        draw_billboard(fb, center_x, bottom_y, scale);
        billboards_drawn++;

        /* Limit close billboards to avoid overdraw */
        if (scale >= 150 && billboards_drawn >= 2) break;
    }
}
