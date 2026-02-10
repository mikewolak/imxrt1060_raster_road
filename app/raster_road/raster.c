/**
 * raster.c - Sky Gradient and Raster Bar Effects
 * Software rendering for i.MX RT1060 RGB565
 *
 * Unlike STM32H7 which uses per-line CLUT interrupts,
 * this renders gradients directly to the framebuffer.
 */

#include "raster.h"
#include "lcd_driver.h"

/* Sine table for wave distortion (8-bit values) */
static const uint8_t sine_table[256] = {
    128,131,134,137,140,143,146,149,152,155,158,162,165,167,170,173,
    176,179,182,185,188,190,193,196,198,201,203,206,208,211,213,215,
    218,220,222,224,226,228,230,232,234,235,237,239,240,241,243,244,
    245,246,248,249,250,250,251,252,253,253,254,254,254,255,255,255,
    255,255,255,255,254,254,254,253,253,252,251,250,250,249,248,246,
    245,244,243,241,240,239,237,235,234,232,230,228,226,224,222,220,
    218,215,213,211,208,206,203,201,198,196,193,190,188,185,182,179,
    176,173,170,167,165,162,158,155,152,149,146,143,140,137,134,131,
    128,124,121,118,115,112,109,106,103,100, 97, 93, 90, 88, 85, 82,
     79, 76, 73, 70, 67, 65, 62, 59, 57, 54, 52, 49, 47, 44, 42, 40,
     37, 35, 33, 31, 29, 27, 25, 23, 21, 20, 18, 16, 15, 14, 12, 11,
     10,  9,  7,  6,  5,  5,  4,  3,  2,  2,  1,  1,  1,  0,  0,  0,
      0,  0,  0,  0,  1,  1,  1,  2,  2,  3,  4,  5,  5,  6,  7,  9,
     10, 11, 12, 14, 15, 16, 18, 20, 21, 23, 25, 27, 29, 31, 33, 35,
     37, 40, 42, 44, 47, 49, 52, 54, 57, 59, 62, 65, 67, 70, 73, 76,
     79, 82, 85, 88, 90, 93, 97,100,103,106,109,112,115,118,121,124
};

/* RGB565 raster bar colors */
static const uint16_t bar_colors_rgb565[8] = {
    0xF800,  /* Red */
    0xFC00,  /* Orange */
    0xFFE0,  /* Yellow */
    0x07E0,  /* Green */
    0x07FF,  /* Cyan */
    0x041F,  /* Light blue */
    0xF81F,  /* Magenta */
    0xFFFF,  /* White */
};

/* State */
static volatile uint32_t g_raster_offset = 0;
static int g_raster_mode = RASTER_MODE_SKY;

void Raster_Init(int mode)
{
    g_raster_mode = mode;
    g_raster_offset = 0;
}

void Raster_SetMode(int mode)
{
    g_raster_mode = mode;
}

void Raster_Update(void)
{
    g_raster_offset++;
}

uint32_t Raster_GetOffset(void)
{
    return g_raster_offset;
}

/**
 * Convert 24-bit RGB to RGB565
 */
static inline uint16_t rgb_to_565(int r, int g, int b)
{
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

/**
 * Get RGB565 color for sky gradient at specific scanline
 */
uint16_t Raster_GetColorRGB565(int scanline, int horizon_y)
{
    if (g_raster_mode == RASTER_MODE_SKY) {
        /* Twilight sky gradient */
        if (scanline < horizon_y) {
            /* Sky gradient: deep blue at top, lighter near horizon */
            int t = (scanline * 256) / horizon_y;

            int r = 40 + (t * 95) / 256;   /* 40 -> 135 */
            int g = 80 + (t * 100) / 256;  /* 80 -> 180 */
            int b = 200 + (t * 55) / 256;  /* 200 -> 255 */

            if (b > 255) b = 255;

            return rgb_to_565(r, g, b);
        } else {
            /* Below horizon - light sky color */
            return rgb_to_565(135, 180, 255);
        }
    } else {
        /* Raster bars mode */
        uint8_t group_sine_idx = (uint8_t)(g_raster_offset);
        int group_y = 45 + ((sine_table[group_sine_idx] * 100) >> 7);  /* Scaled for 272 height */

        uint16_t color = 0x0000;
        int bar_height = 6;   /* Scaled from 10 */
        int base_spacing = 8; /* Scaled from 14 */

        for (int i = 0; i < 8; i++) {
            uint8_t bar_sine_idx = (uint8_t)(g_raster_offset * 3 + i * 28);
            int bar_offset = ((sine_table[bar_sine_idx] * 10) >> 7) - 5;
            int bar_y = group_y + (i * base_spacing) + bar_offset;

            if (scanline >= bar_y && scanline < bar_y + bar_height) {
                int bar_row = scanline - bar_y;
                int brightness;
                if (bar_row < bar_height / 2) {
                    brightness = 128 + (bar_row * 127 / (bar_height / 2));
                } else {
                    brightness = 255 - ((bar_row - bar_height / 2) * 127 / (bar_height / 2));
                }

                /* Apply brightness to bar color */
                uint16_t base = bar_colors_rgb565[i];
                int r = ((base >> 11) & 0x1F) * brightness / 255;
                int g = ((base >> 5) & 0x3F) * brightness / 255;
                int b = (base & 0x1F) * brightness / 255;
                color = (r << 11) | (g << 5) | b;
                break;
            }
        }
        return color;
    }
}

/**
 * Render sky/raster effect to framebuffer
 * Note: FPS/MPH/TrackMap overlays are rendered AFTER this by other functions
 */
void Raster_Render(uint16_t *fb, int horizon_y)
{
    if (horizon_y > LCD_HEIGHT) horizon_y = LCD_HEIGHT;
    if (horizon_y < 0) horizon_y = 0;

    for (int y = 0; y < horizon_y; y++) {
        uint16_t color = Raster_GetColorRGB565(y, horizon_y);
        uint16_t *line = fb + (y * LCD_WIDTH);

        /* Fast fill using 32-bit writes */
        uint32_t color32 = (color << 16) | color;
        uint32_t *line32 = (uint32_t *)line;
        for (int x = 0; x < LCD_WIDTH / 2; x++) {
            line32[x] = color32;
        }
    }
}
