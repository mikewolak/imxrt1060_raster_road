/**
 * trackmap.c - Mini Track Map Display for RGB565
 * Ported from STM32H7 to i.MX RT1060 (480x272)
 */

#include "trackmap.h"
#include "lcd_driver.h"

/* Track map position (top-right, below MPH) - scaled for 480x272 */
#define MAP_SCALE   1   /* 1x scale for smaller screen */
#define MAP_X       (LCD_WIDTH - 90 * MAP_SCALE - 4)  /* Right-aligned */
#define MAP_Y       26  /* Track top (y+19) at 45, 8px below MPH (37+8) */

/* RGB565 colors */
#define COLOR_TRACK_FILL  0x0000   /* Black track interior */
#define COLOR_TRACK       0xF800   /* Red track outline */
#define COLOR_POSITION    0xFFE0   /* Yellow position marker */
#define COLOR_START       0xFFFF   /* White start/finish */

/* Track waypoints (Fuji Speedway) */
#define NUM_WAYPOINTS 82

static const int8_t g_waypoints[NUM_WAYPOINTS][2] = {
    {45,19}, {48,19}, {51,19}, {54,19}, {57,19}, {60,19}, {63,19}, {66,19},
    {69,19}, {72,19}, {75,19}, {77,19}, {80,19}, {83,19}, {86,20}, {88,22},
    {88,25}, {85,27}, {83,28}, {80,28}, {77,28}, {74,29}, {71,30}, {69,31},
    {67,33}, {65,36}, {64,38}, {63,41}, {62,43}, {61,46}, {59,49}, {56,50},
    {53,50}, {51,48}, {50,46}, {50,43}, {50,40}, {50,38}, {51,35}, {52,32},
    {52,30}, {49,30}, {48,33}, {46,35}, {45,37}, {43,40}, {41,43}, {39,45},
    {37,47}, {34,48}, {31,50}, {28,50}, {25,50}, {23,50}, {20,50}, {17,49},
    {14,48}, {12,46}, { 9,45}, { 7,43}, { 5,40}, { 4,38}, { 3,35}, { 2,33},
    { 2,30}, { 2,27}, { 2,24}, { 4,22}, { 6,20}, { 9,19}, {12,19}, {15,19},
    {18,19}, {21,19}, {24,19}, {26,19}, {29,19}, {32,19}, {35,19}, {38,19},
    {41,19}, {44,19},
};

/* Map segment to waypoint */
static int segment_to_waypoint(int segment)
{
    return (segment * 81) / 200;
}

/**
 * Initialize track map
 */
void TrackMap_Init(void)
{
    /* Nothing to initialize for RGB565 mode */
}

/**
 * Draw pixel with bounds checking
 */
static inline void plot(uint16_t *fb, int x, int y, uint16_t color)
{
    if (x >= 0 && x < LCD_WIDTH && y >= 0 && y < LCD_HEIGHT) {
        fb[y * LCD_WIDTH + x] = color;
    }
}

/**
 * Draw line using Bresenham's algorithm
 */
static void draw_line(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = x1 - x0;
    int dy = y1 - y0;
    int sx = (dx > 0) ? 1 : -1;
    int sy = (dy > 0) ? 1 : -1;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;

    int err = dx - dy;

    while (1) {
        plot(fb, x0, y0, color);
        plot(fb, x0 + 1, y0, color);

        if (x0 == x1 && y0 == y1) break;

        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/**
 * Draw filled circle for position marker
 */
static void draw_marker(uint16_t *fb, int cx, int cy, int r, uint16_t color)
{
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx*dx + dy*dy <= r*r) {
                plot(fb, cx + dx, cy + dy, color);
            }
        }
    }
}

/**
 * Draw thick line for track interior
 */
static void draw_thick_fill(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = x1 - x0;
    int dy = y1 - y0;
    int sx = (dx > 0) ? 1 : -1;
    int sy = (dy > 0) ? 1 : -1;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;

    int err = dx - dy;

    while (1) {
        /* Draw 3x3 for thick interior */
        for (int oy = -1; oy <= 1; oy++) {
            for (int ox = -1; ox <= 1; ox++) {
                plot(fb, x0 + ox, y0 + oy, color);
            }
        }

        if (x0 == x1 && y0 == y1) break;

        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/**
 * Render track map
 */
void TrackMap_Render(uint16_t *fb, int segment)
{
    /* First pass: Draw black interior */
    for (int i = 0; i < NUM_WAYPOINTS - 1; i++) {
        int x0 = MAP_X + g_waypoints[i][0] * MAP_SCALE;
        int y0 = MAP_Y + g_waypoints[i][1] * MAP_SCALE;
        int x1 = MAP_X + g_waypoints[i + 1][0] * MAP_SCALE;
        int y1 = MAP_Y + g_waypoints[i + 1][1] * MAP_SCALE;

        draw_thick_fill(fb, x0, y0, x1, y1, COLOR_TRACK_FILL);
    }

    /* Second pass: Draw red outline */
    for (int i = 0; i < NUM_WAYPOINTS - 1; i++) {
        int x0 = MAP_X + g_waypoints[i][0] * MAP_SCALE;
        int y0 = MAP_Y + g_waypoints[i][1] * MAP_SCALE;
        int x1 = MAP_X + g_waypoints[i + 1][0] * MAP_SCALE;
        int y1 = MAP_Y + g_waypoints[i + 1][1] * MAP_SCALE;

        draw_line(fb, x0, y0, x1, y1, COLOR_TRACK);
    }

    /* Draw start/finish marker */
    int sx = MAP_X + g_waypoints[0][0] * MAP_SCALE;
    int sy = MAP_Y + g_waypoints[0][1] * MAP_SCALE;
    for (int dy = -4; dy <= 4; dy++) {
        plot(fb, sx, sy + dy, COLOR_START);
        plot(fb, sx + 1, sy + dy, COLOR_START);
    }

    /* Draw current position marker */
    int wp_idx = segment_to_waypoint(segment);
    if (wp_idx >= NUM_WAYPOINTS) wp_idx = NUM_WAYPOINTS - 1;

    int px = MAP_X + g_waypoints[wp_idx][0] * MAP_SCALE;
    int py = MAP_Y + g_waypoints[wp_idx][1] * MAP_SCALE;

    draw_marker(fb, px, py, 4, COLOR_POSITION);
}
