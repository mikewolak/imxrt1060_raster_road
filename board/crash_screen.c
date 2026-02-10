/**
 * crash_screen.c - LCD Crash Screen for MIMXRT1060-EVK
 *
 * Displays fault information when a HardFault occurs.
 * Uses IBM 8x8 font with 64-bit LDRD optimization for fast rendering.
 * Adapted from STM32H743 version for 480x272 RGB565 display.
 */

#include "fsl_common.h"
#include "lcd_driver.h"
#include "font8x8_64.h"
#include <stdint.h>

/*
 * Layout constants for 480x272 display with 8x8 font
 *
 * Panel: 440px wide (55 chars), 220px tall, centered
 * Each text line = 8px height + 2px spacing = 10px
 */
#define SCREEN_WIDTH    480
#define SCREEN_HEIGHT   272

#define PANEL_WIDTH     440
#define PANEL_HEIGHT    220
#define PANEL_X         ((SCREEN_WIDTH - PANEL_WIDTH) / 2)    /* 20 */
#define PANEL_Y         ((SCREEN_HEIGHT - PANEL_HEIGHT) / 2)  /* 26 */
#define BORDER_WIDTH    2
#define PADDING         6
#define CHAR_WIDTH      8
#define CHAR_HEIGHT     8
#define LINE_SPACING    10

/* RGB565 colors */
#define COL_BLACK       0x0000
#define COL_DARKGRAY    0x2104  /* RGB(32,32,32) */
#define COL_RED         0xF800  /* RGB(255,0,0) */
#define COL_WHITE       0xFFFF
#define COL_YELLOW      0xFFE0  /* RGB(255,255,0) */
#define COL_CYAN        0x07FF  /* RGB(0,255,255) */

/* Content area */
#define CONTENT_X       (PANEL_X + BORDER_WIDTH + PADDING)
#define CONTENT_Y       (PANEL_Y + BORDER_WIDTH + PADDING)
#define CONTENT_WIDTH   (PANEL_WIDTH - 2 * (BORDER_WIDTH + PADDING))
#define CHARS_PER_LINE  (CONTENT_WIDTH / CHAR_WIDTH)  /* ~53 chars */

/* Framebuffer pointer */
static uint16_t *crash_fb;

/**
 * Fill rectangle with color
 */
static void fill_rect(int x, int y, int w, int h, uint16_t color)
{
    for (int py = y; py < y + h && py < SCREEN_HEIGHT; py++) {
        if (py < 0) continue;
        uint16_t *line = crash_fb + py * SCREEN_WIDTH;
        for (int px = x; px < x + w && px < SCREEN_WIDTH; px++) {
            if (px >= 0) line[px] = color;
        }
    }
}

/**
 * Draw horizontal line
 */
static void hline(int x, int y, int w, uint16_t color)
{
    if (y < 0 || y >= SCREEN_HEIGHT) return;
    uint16_t *line = crash_fb + y * SCREEN_WIDTH;
    for (int px = x; px < x + w && px < SCREEN_WIDTH; px++) {
        if (px >= 0) line[px] = color;
    }
}

/**
 * Draw single character using IBM 8x8 font with LDRD
 */
static void put_char(int x, int y, char c, uint16_t color)
{
    if (x < 0 || x + CHAR_WIDTH > SCREEN_WIDTH) return;
    if (y < 0 || y + CHAR_HEIGHT > SCREEN_HEIGHT) return;

    uint8_t ch = (uint8_t)c;
    if (ch >= 128) ch = '?';

    /* Load entire glyph with single 64-bit LDRD */
    uint64_t glyph = font8x8_get_glyph(ch);

    for (int row = 0; row < 8; row++) {
        uint8_t bits = font8x8_get_row(glyph, row);
        uint16_t *line = crash_fb + (y + row) * SCREEN_WIDTH + x;

        /* Unrolled for speed - MSB is leftmost pixel */
        if (bits & 0x80) line[0] = color;
        if (bits & 0x40) line[1] = color;
        if (bits & 0x20) line[2] = color;
        if (bits & 0x10) line[3] = color;
        if (bits & 0x08) line[4] = color;
        if (bits & 0x04) line[5] = color;
        if (bits & 0x02) line[6] = color;
        if (bits & 0x01) line[7] = color;
    }
}

/**
 * Draw string at position
 */
static void put_string(int x, int y, const char *str, uint16_t color)
{
    while (*str) {
        put_char(x, y, *str++, color);
        x += CHAR_WIDTH;
    }
}

/**
 * Draw string centered within a given width
 */
static void put_string_centered(int x, int y, int width, const char *str, uint16_t color)
{
    int len = 0;
    const char *p = str;
    while (*p++) len++;

    int text_width = len * CHAR_WIDTH;
    int start_x = x + (width - text_width) / 2;
    put_string(start_x, y, str, color);
}

/**
 * Calculate string length
 */
static int str_len(const char *str)
{
    int len = 0;
    while (*str++) len++;
    return len;
}

/**
 * Convert uint32 to hex string (uppercase, with 0x prefix)
 */
static void u32_to_hex(uint32_t val, char *buf)
{
    static const char hex[] = "0123456789ABCDEF";
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 8; i++) {
        buf[2 + i] = hex[(val >> (28 - i * 4)) & 0xF];
    }
    buf[10] = '\0';
}

/**
 * Convert uint32 to decimal string
 */
static void u32_to_dec(uint32_t val, char *buf)
{
    if (val == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    char tmp[12];
    int i = 0;
    while (val > 0) {
        tmp[i++] = '0' + (val % 10);
        val /= 10;
    }
    int j = 0;
    while (i > 0) buf[j++] = tmp[--i];
    buf[j] = '\0';
}

/**
 * Decode fault type from CFSR/HFSR
 */
static const char* decode_fault_type(uint32_t cfsr, uint32_t hfsr)
{
    /* Check for forced hard fault */
    if (hfsr & (1 << 30)) {
        /* Memory management faults */
        if (cfsr & 0x00000001) return "IACCVIOL";
        if (cfsr & 0x00000002) return "DACCVIOL";
        if (cfsr & 0x00000008) return "MUNSTKERR";
        if (cfsr & 0x00000010) return "MSTKERR";
        if (cfsr & 0x00000020) return "MLSPERR";

        /* Bus faults */
        if (cfsr & 0x00000100) return "IBUSERR";
        if (cfsr & 0x00000200) return "PRECISERR";
        if (cfsr & 0x00000400) return "IMPRECISERR";
        if (cfsr & 0x00000800) return "UNSTKERR";
        if (cfsr & 0x00001000) return "STKERR";
        if (cfsr & 0x00002000) return "LSPERR";

        /* Usage faults */
        if (cfsr & 0x00010000) return "UNDEFINSTR";
        if (cfsr & 0x00020000) return "INVSTATE";
        if (cfsr & 0x00040000) return "INVPC";
        if (cfsr & 0x00080000) return "NOCP";
        if (cfsr & 0x01000000) return "UNALIGNED";
        if (cfsr & 0x02000000) return "DIVBYZERO";
    }

    /* Vector table read fault */
    if (hfsr & (1 << 1)) return "VECTTBL";

    return "HARD FAULT";
}

/**
 * Fault info structure (passed from HardFault_Handler_C)
 */
typedef struct {
    uint32_t magic;
    uint32_t r0, r1, r2, r3, r12;
    uint32_t lr, pc, xpsr;
    uint32_t cfsr, hfsr, bfar, mmfar;
    uint32_t sp;
    uint32_t uptime_ms;
} FaultInfo_t;

/**
 * Display crash screen with fault details
 */
void CrashScreen_Show(volatile void *info_ptr)
{
    volatile FaultInfo_t *info = (volatile FaultInfo_t *)info_ptr;

    /* Get framebuffer - use front buffer since we're halted */
    crash_fb = LCD_GetFrontBuffer();

    /* Clear entire screen to black */
    fill_rect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COL_BLACK);

    /* Draw panel background (dark gray) */
    fill_rect(PANEL_X, PANEL_Y, PANEL_WIDTH, PANEL_HEIGHT, COL_DARKGRAY);

    /* Draw red border */
    for (int i = 0; i < BORDER_WIDTH; i++) {
        hline(PANEL_X + i, PANEL_Y + i, PANEL_WIDTH - 2 * i, COL_RED);
        hline(PANEL_X + i, PANEL_Y + PANEL_HEIGHT - 1 - i, PANEL_WIDTH - 2 * i, COL_RED);
        /* Vertical borders */
        for (int py = PANEL_Y + i; py < PANEL_Y + PANEL_HEIGHT - i; py++) {
            crash_fb[py * SCREEN_WIDTH + PANEL_X + i] = COL_RED;
            crash_fb[py * SCREEN_WIDTH + PANEL_X + PANEL_WIDTH - 1 - i] = COL_RED;
        }
    }

    int y = CONTENT_Y;

    /* Title - centered */
    put_string_centered(CONTENT_X, y, CONTENT_WIDTH, "*** SYSTEM FAULT ***", COL_YELLOW);
    y += LINE_SPACING + 2;

    /* Separator line */
    hline(CONTENT_X, y, CONTENT_WIDTH, COL_RED);
    y += 4;

    /* Fault type */
    const char *fault_type = decode_fault_type(info->cfsr, info->hfsr);
    put_string(CONTENT_X, y, "TYPE:", COL_WHITE);
    put_string(CONTENT_X + 6 * CHAR_WIDTH, y, fault_type, COL_YELLOW);
    y += LINE_SPACING;

    /* PC, LR, SP - key registers on one line */
    char hex[12];
    int col_width = CONTENT_WIDTH / 3;

    put_string(CONTENT_X, y, "PC:", COL_WHITE);
    u32_to_hex(info->pc, hex);
    put_string(CONTENT_X + 3 * CHAR_WIDTH, y, hex, COL_CYAN);

    put_string(CONTENT_X + col_width, y, "LR:", COL_WHITE);
    u32_to_hex(info->lr, hex);
    put_string(CONTENT_X + col_width + 3 * CHAR_WIDTH, y, hex, COL_CYAN);

    put_string(CONTENT_X + 2 * col_width, y, "SP:", COL_WHITE);
    u32_to_hex(info->sp, hex);
    put_string(CONTENT_X + 2 * col_width + 3 * CHAR_WIDTH, y, hex, COL_CYAN);
    y += LINE_SPACING;

    /* R0, R1, R2 */
    put_string(CONTENT_X, y, "R0:", COL_WHITE);
    u32_to_hex(info->r0, hex);
    put_string(CONTENT_X + 3 * CHAR_WIDTH, y, hex, COL_CYAN);

    put_string(CONTENT_X + col_width, y, "R1:", COL_WHITE);
    u32_to_hex(info->r1, hex);
    put_string(CONTENT_X + col_width + 3 * CHAR_WIDTH, y, hex, COL_CYAN);

    put_string(CONTENT_X + 2 * col_width, y, "R2:", COL_WHITE);
    u32_to_hex(info->r2, hex);
    put_string(CONTENT_X + 2 * col_width + 3 * CHAR_WIDTH, y, hex, COL_CYAN);
    y += LINE_SPACING;

    /* R3, R12, xPSR */
    put_string(CONTENT_X, y, "R3:", COL_WHITE);
    u32_to_hex(info->r3, hex);
    put_string(CONTENT_X + 3 * CHAR_WIDTH, y, hex, COL_CYAN);

    put_string(CONTENT_X + col_width, y, "R12:", COL_WHITE);
    u32_to_hex(info->r12, hex);
    put_string(CONTENT_X + col_width + 4 * CHAR_WIDTH, y, hex, COL_CYAN);

    put_string(CONTENT_X + 2 * col_width, y, "xPSR:", COL_WHITE);
    u32_to_hex(info->xpsr, hex);
    put_string(CONTENT_X + 2 * col_width + 5 * CHAR_WIDTH, y, hex, COL_CYAN);
    y += LINE_SPACING + 2;

    /* Separator */
    hline(CONTENT_X, y, CONTENT_WIDTH, COL_WHITE);
    y += 4;

    /* Fault status registers */
    put_string(CONTENT_X, y, "CFSR:", COL_WHITE);
    u32_to_hex(info->cfsr, hex);
    put_string(CONTENT_X + 5 * CHAR_WIDTH, y, hex, COL_CYAN);

    put_string(CONTENT_X + col_width + 16, y, "HFSR:", COL_WHITE);
    u32_to_hex(info->hfsr, hex);
    put_string(CONTENT_X + col_width + 16 + 5 * CHAR_WIDTH, y, hex, COL_CYAN);
    y += LINE_SPACING;

    /* Bus/Memory fault addresses (if valid) */
    if (info->cfsr & 0x00008000) {  /* BFARVALID */
        put_string(CONTENT_X, y, "BFAR:", COL_WHITE);
        u32_to_hex(info->bfar, hex);
        put_string(CONTENT_X + 5 * CHAR_WIDTH, y, hex, COL_CYAN);
    }
    if (info->cfsr & 0x00000080) {  /* MMARVALID */
        put_string(CONTENT_X + col_width + 16, y, "MMFAR:", COL_WHITE);
        u32_to_hex(info->mmfar, hex);
        put_string(CONTENT_X + col_width + 16 + 6 * CHAR_WIDTH, y, hex, COL_CYAN);
    }
    y += LINE_SPACING + 2;

    /* Separator */
    hline(CONTENT_X, y, CONTENT_WIDTH, COL_RED);
    y += 4;

    /* Uptime */
    put_string(CONTENT_X, y, "UPTIME:", COL_WHITE);
    uint32_t ms = info->uptime_ms;
    uint32_t secs = ms / 1000;
    uint32_t mins = secs / 60;
    secs = secs % 60;
    ms = ms % 1000;

    char time_str[32];
    int pos = 0;

    if (mins > 0) {
        char num[12];
        u32_to_dec(mins, num);
        int i = 0;
        while (num[i]) time_str[pos++] = num[i++];
        time_str[pos++] = 'm';
        time_str[pos++] = ' ';
    }

    char num[12];
    u32_to_dec(secs, num);
    int i = 0;
    while (num[i]) time_str[pos++] = num[i++];
    time_str[pos++] = '.';

    /* Milliseconds with leading zeros */
    u32_to_dec(ms, num);
    int ms_len = str_len(num);
    for (int pad = 0; pad < 3 - ms_len; pad++) time_str[pos++] = '0';
    i = 0;
    while (num[i]) time_str[pos++] = num[i++];
    time_str[pos++] = 's';
    time_str[pos] = '\0';

    put_string(CONTENT_X + 8 * CHAR_WIDTH, y, time_str, COL_CYAN);
    y += LINE_SPACING + 2;

    /* Stack peek - show 4 words from SP (compact for smaller screen) */
    put_string(CONTENT_X, y, "STACK:", COL_WHITE);
    y += LINE_SPACING;

    uint32_t *sp_ptr = (uint32_t *)info->sp;
    u32_to_hex((uint32_t)sp_ptr, hex);
    put_string(CONTENT_X, y, hex, COL_WHITE);
    put_string(CONTENT_X + 10 * CHAR_WIDTH, y, ":", COL_WHITE);

    for (int col = 0; col < 4; col++) {
        u32_to_hex(sp_ptr[col], hex);
        put_string(CONTENT_X + 12 * CHAR_WIDTH + col * 11 * CHAR_WIDTH, y, hex, COL_CYAN);
    }
    y += LINE_SPACING + 4;

    /* Footer - centered */
    put_string_centered(CONTENT_X, y, CONTENT_WIDTH, "SYSTEM HALTED - RESET REQUIRED", COL_RED);

    /* Flush D-cache to ensure framebuffer is updated */
    SCB_CleanDCache();
}
