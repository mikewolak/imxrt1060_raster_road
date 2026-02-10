/**
 * mercator.c - 3D Rotating Mercator Text
 *
 * Text wrapped on sphere using Mercator projection.
 * Ported from STM32H7 (800x480 L8) to i.MX RT1060 (480x272 RGB565)
 */

#include "mercator.h"
#include "lcd_driver.h"
#include "font8x8_64.h"

/* Maximum points on sphere */
#define MAX_MERCATOR_POINTS 512

/* Point on sphere surface */
typedef struct {
    int16_t theta;    /* Longitude angle (0-255 = 0-360 degrees) */
    int16_t phi;      /* Latitude offset from equator */
    uint8_t visible;
} mercator_point_t;

/* Cosine table (256 entries, -127 to +127) */
static const int8_t cos_table[256] = {
     127, 127, 127, 126, 126, 125, 124, 123, 122, 121, 120, 118, 117, 115, 113, 111,
     109, 107, 105, 103, 100,  98,  95,  93,  90,  87,  84,  81,  78,  75,  72,  69,
      65,  62,  59,  55,  52,  48,  45,  41,  38,  34,  30,  27,  23,  19,  16,  12,
       8,   4,   1,  -3,  -7, -11, -14, -18, -22, -25, -29, -33, -36, -40, -44, -47,
     -51, -54, -58, -61, -65, -68, -71, -75, -78, -81, -84, -87, -90, -92, -95, -98,
    -100,-103,-105,-107,-109,-111,-113,-115,-117,-118,-120,-121,-122,-123,-124,-125,
    -126,-126,-127,-127,-127,-127,-127,-127,-127,-126,-126,-125,-124,-123,-122,-121,
    -120,-118,-117,-115,-113,-111,-109,-107,-105,-103,-100, -98, -95, -93, -90, -87,
     -84, -81, -78, -75, -72, -69, -65, -62, -59, -55, -52, -48, -45, -41, -38, -34,
     -30, -27, -23, -19, -16, -12,  -8,  -4,  -1,   3,   7,  11,  14,  18,  22,  25,
      29,  33,  36,  40,  44,  47,  51,  54,  58,  61,  65,  68,  71,  75,  78,  81,
      84,  87,  90,  92,  95,  98, 100, 103, 105, 107, 109, 111, 113, 115, 117, 118,
     120, 121, 122, 123, 124, 125, 126, 126, 127, 127, 127, 127, 127, 127, 127, 126,
     126, 125, 124, 123, 122, 121, 120, 118, 117, 115, 113, 111, 109, 107, 105, 103,
     100,  98,  95,  93,  90,  87,  84,  81,  78,  75,  72,  69,  65,  62,  59,  55,
      52,  48,  45,  41,  38,  34,  30,  27,  23,  19,  16,  12,   8,   4,   1,  -3,
};

/* Fast trig */
static inline int8_t fast_cos(uint8_t angle) {
    return cos_table[angle];
}

static inline int8_t fast_sin(uint8_t angle) {
    return cos_table[(uint8_t)(angle - 64)];
}

/* State */
static mercator_point_t mercator_points[MAX_MERCATOR_POINTS];
static int num_mercator_points = 0;
static uint8_t mercator_rotation = 0;
static int8_t mercator_speed = -1;
static int mercator_center_x = MERCATOR_CENTER_X;
static int mercator_center_y = MERCATOR_CENTER_Y;
static int mercator_radius = MERCATOR_RADIUS;

/* Ball color - default red */
static uint16_t mercator_base_color = 0xF800;

/**
 * Apply brightness to RGB565 color
 * brightness: 0-255
 */
static inline uint16_t apply_brightness_rgb565(uint16_t color, int brightness)
{
    int r = (color >> 11) & 0x1F;
    int g = (color >> 5) & 0x3F;
    int b = color & 0x1F;

    r = (r * brightness) >> 8;
    g = (g * brightness) >> 8;
    b = (b * brightness) >> 8;

    return (r << 11) | (g << 5) | b;
}

/**
 * Initialize mercator system with text string
 */
void Mercator_Init(const char *text)
{
    num_mercator_points = 0;

    /* Calculate text width */
    int len = 0;
    for (const char *p = text; *p; p++) len++;

    /* Sample text bitmap and create sphere points */
    for (int char_idx = 0; char_idx < len && num_mercator_points < MAX_MERCATOR_POINTS; char_idx++) {
        uint8_t ch = (uint8_t)text[char_idx];
        if (ch >= 128) continue;

        uint64_t glyph = font8x8_get_glyph(ch);
        int base_x = char_idx * 8;

        for (int y = 0; y < 8 && num_mercator_points < MAX_MERCATOR_POINTS; y++) {
            uint8_t row = font8x8_get_row(glyph, y);
            for (int x = 0; x < 8 && num_mercator_points < MAX_MERCATOR_POINTS; x++) {
                if ((row >> (7 - x)) & 1) {
                    int tx = base_x + x;
                    /* Map X to theta (angle around sphere) */
                    mercator_points[num_mercator_points].theta = tx * 2;
                    /* Map Y to vertical offset from equator */
                    mercator_points[num_mercator_points].phi = y - 4;
                    mercator_points[num_mercator_points].visible = 1;
                    num_mercator_points++;
                }
            }
        }
    }

    /* If no points, create test ring */
    if (num_mercator_points == 0) {
        for (int i = 0; i < 32; i++) {
            mercator_points[num_mercator_points].theta = i * 8;
            mercator_points[num_mercator_points].phi = 0;
            mercator_points[num_mercator_points].visible = 1;
            num_mercator_points++;
        }
    }
}

/**
 * Update mercator rotation
 */
void Mercator_Update(void)
{
    mercator_rotation += mercator_speed;
}

/**
 * Render mercator balls into framebuffer (RGB565)
 */
void Mercator_Render(uint16_t *fb)
{
    for (int i = 0; i < num_mercator_points; i++) {
        uint8_t theta = mercator_points[i].theta + mercator_rotation;
        int y_offset = mercator_points[i].phi;

        int sin_theta = fast_sin(theta);
        int cos_theta = fast_cos(theta);

        /* Z depth: cos(theta) - front when positive */
        int z3d = (mercator_radius * cos_theta) >> 7;

        /* Only render front-facing points */
        if (z3d < 0) continue;

        /* X position: sin(theta) * radius */
        int x3d = (mercator_radius * sin_theta) >> 7;

        /* Project to 2D screen */
        int screen_x = mercator_center_x + x3d;
        /* Scale Y offset for smaller screen (5 instead of 8) */
        int screen_y = mercator_center_y + y_offset * 5;

        /* Depth-based brightness (128-255 range) */
        int brightness = 128 + (z3d * 127) / mercator_radius;
        if (brightness < 128) brightness = 128;
        if (brightness > 255) brightness = 255;

        uint16_t color = apply_brightness_rgb565(mercator_base_color, brightness);

        /* Ball size - depth-scaled (2-5 pixels for smaller screen) */
        int ball_size = 2 + (z3d * 3) / mercator_radius;
        if (ball_size < 2) ball_size = 2;
        if (ball_size > 5) ball_size = 5;

        /* Render filled circle */
        int half = ball_size / 2;
        for (int dy = -half; dy <= half; dy++) {
            int py = screen_y + dy;
            if (py < 0 || py >= LCD_HEIGHT) continue;

            uint16_t *line = fb + (py * LCD_WIDTH);

            for (int dx = -half; dx <= half; dx++) {
                int px = screen_x + dx;
                if (px < 0 || px >= LCD_WIDTH) continue;

                if (dx*dx + dy*dy <= half*half) {
                    line[px] = color;
                }
            }
        }
    }
}

/**
 * Set rotation speed
 */
void Mercator_SetSpeed(int8_t speed)
{
    mercator_speed = speed;
}

/**
 * Set center position
 */
void Mercator_SetCenter(int x, int y)
{
    mercator_center_x = x;
    mercator_center_y = y;
}

/**
 * Set radius
 */
void Mercator_SetRadius(int radius)
{
    mercator_radius = radius;
}

/**
 * Set ball color (RGB565)
 */
void Mercator_SetColor(uint16_t color)
{
    mercator_base_color = color;
}
