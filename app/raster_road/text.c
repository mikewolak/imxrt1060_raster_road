/**
 * text.c - Text Rendering for RGB565
 * Ported from STM32H7 L8 to i.MX RT1060 RGB565
 *
 * Uses 8-shade gradient system matching original CLUT-based rendering
 */

#include "text.h"
#include "font_16x16.h"
#include "lcd_driver.h"

/* Number of gradient shades for anti-aliased text */
#define NUM_TEXT_SHADES 8

/* Pre-computed text color gradients - initialized per color */
static uint16_t s_text_gradient[NUM_TEXT_SHADES];
static uint16_t s_current_base_color = 0;

void Text_Init(void)
{
    /* Initialize with default cyan-white gradient (matches STM32 original) */
    s_current_base_color = 0;  /* Force rebuild on first use */
}

/**
 * Build 8-shade gradient from base color
 * Matches STM32 CLUT gradient: brightness from 32 to 255
 */
static void build_text_gradient(uint16_t base_color)
{
    if (base_color == s_current_base_color && s_current_base_color != 0) {
        return;  /* Already built */
    }
    s_current_base_color = base_color;

    /* Extract base RGB565 components */
    int br = (base_color >> 11) & 0x1F;
    int bg = (base_color >> 5) & 0x3F;
    int bb = base_color & 0x1F;

    /* Scale to 8-bit for gradient calculation */
    int r8 = (br * 255) / 31;
    int g8 = (bg * 255) / 63;
    int b8 = (bb * 255) / 31;

    /* Build 8 shades from dark (12.5%) to full brightness (100%) */
    for (int shade = 0; shade < NUM_TEXT_SHADES; shade++) {
        /* Brightness levels: 32, 64, 96, 128, 160, 192, 224, 255 */
        int brightness = 32 + (shade * 32);
        if (brightness > 255) brightness = 255;

        /* Apply brightness to color */
        int sr = (r8 * brightness) / 255;
        int sg = (g8 * brightness) / 255;
        int sb = (b8 * brightness) / 255;

        /* Convert back to RGB565 */
        int r5 = (sr * 31) / 255;
        int g6 = (sg * 63) / 255;
        int b5 = (sb * 31) / 255;

        s_text_gradient[shade] = (r5 << 11) | (g6 << 5) | b5;
    }
}

/**
 * Calculate total pixel width of text string (16x16 font)
 */
int Text_GetWidth16(const char *text)
{
    int len = 0;
    while (*text++) len++;
    return len * FONT_16_WIDTH;
}

/**
 * Render a string at given position (16x16 font) with gradient anti-aliasing
 */
void Text_Render16(uint16_t *fb, const char *str, int x_pos, int y_pos, uint16_t color)
{
    /* Build gradient for this color */
    build_text_gradient(color);

    int ci = 0;
    while (str[ci]) {
        char c = str[ci];
        const uint8_t *glyph = font_16_get_glyph(c);

        for (int row = 0; row < FONT_16_HEIGHT; row++) {
            int screen_y = y_pos + row;
            if (screen_y < 0 || screen_y >= LCD_HEIGHT) continue;

            uint16_t *line = fb + (screen_y * LCD_WIDTH);
            const uint8_t *glyph_row = glyph + (row * FONT_16_WIDTH);

            for (int gx = 0; gx < FONT_16_WIDTH; gx++) {
                int px = x_pos + (ci * FONT_16_WIDTH) + gx;
                if (px >= 0 && px < LCD_WIDTH) {
                    uint8_t gray = glyph_row[gx];
                    if (gray > 16) {
                        /* Map grayscale (0-255) to shade index (0-7) */
                        int shade = gray >> 5;
                        if (shade > 7) shade = 7;
                        line[px] = s_text_gradient[shade];
                    }
                }
            }
        }
        ci++;
    }
}

/**
 * Render scrolling marquee text (16x16 font) with gradient anti-aliasing
 */
void Text_RenderMarquee16(uint16_t *fb, const char *text, int32_t scroll_x,
                          int y_pos, int y_offset, uint16_t color)
{
    int total_width = Text_GetWidth16(text);
    if (total_width == 0) return;

    /* Build gradient for this color */
    build_text_gradient(color);

    /* Wrap scroll position */
    while (scroll_x < 0) scroll_x += total_width;
    scroll_x = scroll_x % total_width;

    /* Calculate starting character */
    int char_idx = scroll_x / FONT_16_WIDTH;
    int pixel_offset = scroll_x % FONT_16_WIDTH;

    /* Actual marquee Y position with offset */
    int marquee_y = y_pos + y_offset;

    /* Render each scanline */
    for (int row = 0; row < FONT_16_HEIGHT; row++) {
        int screen_y = marquee_y + row;
        if (screen_y < 0 || screen_y >= LCD_HEIGHT) continue;

        uint16_t *line = fb + (screen_y * LCD_WIDTH);

        /* Render characters across screen */
        int screen_x = -pixel_offset;
        int ci = char_idx;

        while (screen_x < LCD_WIDTH) {
            char c = text[ci];
            if (c == '\0') {
                ci = 0;
                c = text[ci];
            }

            const uint8_t *glyph = font_16_get_glyph(c);
            const uint8_t *glyph_row = glyph + (row * FONT_16_WIDTH);

            for (int gx = 0; gx < FONT_16_WIDTH; gx++) {
                int px = screen_x + gx;
                if (px >= 0 && px < LCD_WIDTH) {
                    uint8_t gray = glyph_row[gx];
                    if (gray > 16) {
                        /* Map grayscale (0-255) to shade index (0-7) */
                        int shade = gray >> 5;
                        if (shade > 7) shade = 7;
                        line[px] = s_text_gradient[shade];
                    }
                }
            }

            screen_x += FONT_16_WIDTH;
            ci++;
        }
    }
}

/*
 * FPS Measurement System
 */
#define FPS_WINDOW_MS       500
#define FPS_MIN_WINDOW_MS   100

static uint32_t fps_window_start_tick = 0;
static uint32_t fps_frame_count = 0;
static uint32_t fps_hundredths = 6000;

void Text_FPS_Update(uint32_t current_tick_ms)
{
    if (fps_window_start_tick == 0) {
        fps_window_start_tick = current_tick_ms;
        fps_frame_count = 0;
        return;
    }

    fps_frame_count++;
    uint32_t elapsed = current_tick_ms - fps_window_start_tick;

    if (elapsed >= FPS_WINDOW_MS) {
        if (elapsed >= FPS_MIN_WINDOW_MS) {
            uint64_t numerator = (uint64_t)fps_frame_count * 100000ULL;
            fps_hundredths = (uint32_t)(numerator / elapsed);
        }
        fps_window_start_tick = current_tick_ms;
        fps_frame_count = 0;
    }
}

uint32_t Text_GetFPS_Hundredths(void)
{
    return fps_hundredths;
}

void Text_RenderFPS16(uint16_t *fb, uint16_t color)
{
    char fps_str[12];
    uint32_t whole = fps_hundredths / 100;
    uint32_t frac = fps_hundredths % 100;

    fps_str[0] = 'F';
    fps_str[1] = 'P';
    fps_str[2] = 'S';
    fps_str[3] = ':';
    fps_str[4] = ' ';

    int pos = 5;
    if (whole >= 100) {
        fps_str[pos++] = '0' + (whole / 100);
        whole %= 100;
        fps_str[pos++] = '0' + (whole / 10);
        fps_str[pos++] = '0' + (whole % 10);
    } else if (whole >= 10) {
        fps_str[pos++] = '0' + (whole / 10);
        fps_str[pos++] = '0' + (whole % 10);
    } else {
        fps_str[pos++] = '0' + whole;
    }

    fps_str[pos++] = '.';
    fps_str[pos++] = '0' + (frac / 10);
    fps_str[pos++] = '0' + (frac % 10);
    fps_str[pos] = '\0';

    int str_len = pos;
    int text_width = str_len * FONT_16_WIDTH;
    int x_pos = LCD_WIDTH - text_width - 4;
    int y_pos = 4;

    Text_Render16(fb, fps_str, x_pos, y_pos, color);
}

void Text_RenderMPH16(uint16_t *fb, int mph, uint16_t color)
{
    char mph_str[10];

    mph_str[0] = 'M';
    mph_str[1] = 'P';
    mph_str[2] = 'H';
    mph_str[3] = ':';
    mph_str[4] = ' ';

    int pos = 5;
    if (mph >= 100) {
        mph_str[pos++] = '0' + (mph / 100);
        mph %= 100;
        mph_str[pos++] = '0' + (mph / 10);
        mph_str[pos++] = '0' + (mph % 10);
    } else if (mph >= 10) {
        mph_str[pos++] = '0' + (mph / 10);
        mph_str[pos++] = '0' + (mph % 10);
    } else {
        mph_str[pos++] = '0' + mph;
    }
    mph_str[pos] = '\0';

    int str_len = pos;
    int text_width = str_len * FONT_16_WIDTH;
    int x_pos = LCD_WIDTH - text_width - 4;
    int y_pos = 4 + FONT_16_HEIGHT + 2;

    Text_Render16(fb, mph_str, x_pos, y_pos, color);
}
