/**
 * road.c - Pole Position Style Road Rendering
 *
 * Pseudo-3D road with curves and hills.
 * Ported from STM32H7 (800x480 L8) to i.MX RT1060 (480x272 RGB565)
 */

#include "road.h"
#include "raster.h"
#include "lcd_driver.h"

/* Camera/perspective - fixed point (8.8 format) */
#define CAMERA_HEIGHT_FP  (100 << 8)   /* Scaled for smaller screen */
#define STRIPE_WIDTH_FP   (1 << 7)
#define SEGMENT_LENGTH_FP ((5 * 256 * 175) / 100)

/* Road rendering constants - scaled for 480x272 */
#define RUMBLE_WIDTH      18   /* 30 * 480/800 */
#define CENTER_LINE_WIDTH 7    /* 12 * 480/800 */

/*
 * Speed/Distance Model (from STM32 version)
 */
#define SPEED_MPH         120    /* Current speed in MPH */
#define ROAD_SPEED_FP     ((SPEED_MPH * 381) / 1000)

/* RGB565 road colors */
#define ROAD_GRAY_LIGHT   0x9CD3   /* Light road gray */
#define ROAD_GRAY_DARK    0x630C   /* Dark road gray */
#define GRASS_GREEN_LIGHT 0x0660   /* Light grass green */
#define GRASS_GREEN_DARK  0x0440   /* Dark grass green */
#define RUMBLE_RED        0xF800   /* Red rumble strip */
#define RUMBLE_WHITE      0xFFFF   /* White rumble strip */
#define CENTER_WHITE      0xFFFF   /* Center line white */
#define SKY_BLUE          0x5D9F   /* Sky blue for horizon */

/*
 * Track segment with 8.8 fixed-point curve
 */
typedef struct {
    int16_t curve_fp;  /* 8.8 fixed point curve amount */
    int8_t elevation;  /* -128 to 127: height change */
} TrackSegment;

/*
 * Fuji Speedway Track Data (from STM32 version)
 */
static const TrackSegment g_track[TRACK_LENGTH] = {
    /* Main straight */
    {  -7,  0},{  -3,  0},{   1,  0},{   7,  0},{  13,  0},{  17,  0},{  19,  0},{  20,  0},{  21,  0},{  20,  0},
    {  19,  0},{  17,  0},{  14,  0},{  14,  0},{  16,  0},{  17,  0},{  18,  0},{  22,  0},{  31,  0},{  39,  0},
    /* First corner - sweeping right */
    {  45,  0},{  55,  0},{  71,  0},{  85,  0},{  94,  0},{ 113,  0},{ 134,  0},{ 153,  0},{ 168,  0},{ 188,  0},
    { 200,  0},{ 202,  0},{ 212,  0},{ 212,  0},{ 200,  0},{ 193,  0},{ 194,  0},{ 186,  0},{ 174,  0},{ 175,  0},
    { 177,  0},{ 182,  0},{ 188,  0},{ 204,  0},{ 216,  0},{ 224,  0},{ 244,  0},{ 248,  0},{ 249,  0},{ 241,  0},
    /* Gentle curve easing to straight */
    { 235,  0},{ 219,  0},{ 195,  0},{ 175,  0},{ 150,  0},{ 132,  0},{ 110,  0},{  94,  0},{  78,  0},{  59,  0},
    {  49,  0},{  38,  0},{  26,  0},{  18,  0},{  14,  0},{  11,  0},{   7,  0},{   5,  0},{   5,  0},{   5,  0},
    {   5,  0},{   5,  0},{   5,  0},{   4,  0},{   3,  0},{   2,  0},{   2,  0},{   1,  0},{   0,  0},{   0,  0},
    /* Back straight */
    {   0,  0},{   0,  0},{   0,  0},{   0,  0},{   0,  0},{  -2,  0},{  -4,  0},{  -6,  0},{  -9,  0},{ -13,  0},
    { -16,  0},{ -18,  0},{ -20,  0},{ -23,  0},{ -25,  0},{ -15,  0},{   8,  0},{  33,  0},{  87,  0},{ 142,  0},
    /* HAIRPIN - sharp right turn! */
    { 220,  0},{ 290,  0},{ 363,  0},{ 426,  0},{ 468,  0},{ 510,  0},{ 512,  0},{ 510,  0},{ 477,  0},{ 458,  0},
    { 414,  0},{ 372,  0},{ 329,  0},{ 287,  0},{ 247,  0},{ 203,  0},{ 169,  0},{ 127,  0},{ 104,  0},{  77,  0},
    /* S-curve approach */
    {  59,  0},{  41,  0},{  32,  0},{  27,  0},{  18,  0},{  12,  0},{   8,  0},{  -1,  0},{ -12,  0},{ -25,  0},
    { -38,  0},{ -57,  0},{ -72,  0},{ -87,  0},{-106,  0},{-122,  0},{-140,  0},{ -78,  0},{  -4,  0},{  88,  0},
    /* S-curves - dramatic direction changes */
    { 185,  0},{ 282,  0},{ 388,  0},{ 423,  0},{ 441,  0},{ 374,  0},{ 288,  0},{ 185,  0},{  78,  0},{ -26,  0},
    {-140,  0},{-179,  0},{-194,  0},{-203,  0},{-204,  0},{-199,  0},{-200,  0},{-202,  0},{-201,  0},{-199,  0},
    /* Final curve - sweeping left */
    {-203,  0},{-211,  0},{-213,  0},{-218,  0},{-231,  0},{-241,  0},{-261,  0},{-294,  0},{-318,  0},{-352,  0},
    {-375,  0},{-401,  0},{-406,  0},{-399,  0},{-390,  0},{-356,  0},{-329,  0},{-284,  0},{-251,  0},{-215,  0},
    /* Final straight back to start */
    {-176,  0},{-151,  0},{-118,  0},{ -96,  0},{ -75,  0},{ -59,  0},{ -45,  0},{ -32,  0},{ -28,  0},{ -23,  0},
    { -17,  0},{ -15,  0},{ -14,  0},{ -13,  0},{ -13,  0},{ -13,  0},{ -14,  0},{ -14,  0},{ -14,  0},{ -12,  0},
};

/* Road state */
static int32_t g_road_z_offset = 0;
static int32_t g_road_position = 0;
static int32_t g_speed_mph = SPEED_MPH;
static int32_t g_speed_fp = ROAD_SPEED_FP;

/* Exported state for external use */
int32_t g_horizon_parallax = 0;
int32_t g_horizon_elevation = 0;
static int32_t g_current_curve = 0;

/**
 * Initialize road system
 */
void Road_Init(void)
{
    g_road_z_offset = 0;
    g_road_position = 0;
    g_speed_mph = SPEED_MPH;
    g_speed_fp = ROAD_SPEED_FP;
    g_horizon_parallax = 0;
    g_horizon_elevation = 0;
    g_current_curve = 0;
}

/**
 * Get track segment at given Z distance
 */
static inline int Track_GetSegment(int32_t z_world)
{
    int seg = (z_world / SEGMENT_LENGTH_FP) % TRACK_LENGTH;
    if (seg < 0) seg += TRACK_LENGTH;
    return seg;
}

/**
 * Update road position
 */
void Road_Update(void)
{
    g_road_z_offset += g_speed_fp;
    g_road_position += g_speed_fp;

    /* Wrap to prevent overflow */
    if (g_road_z_offset > (1000 << 8)) {
        g_road_z_offset -= (1000 << 8);
    }

    int32_t track_end = TRACK_LENGTH * SEGMENT_LENGTH_FP;
    if (g_road_position >= track_end) {
        g_road_position -= track_end;
    }
}

/**
 * Get current horizon Y position
 */
int Road_GetHorizonY(void)
{
    int horizon_y = ROAD_HORIZON_Y - g_horizon_elevation;
    if (horizon_y < 50) horizon_y = 50;
    if (horizon_y > 250) horizon_y = 250;
    return horizon_y;
}

int32_t Road_GetParallax(void) { return g_horizon_parallax; }
int32_t Road_GetElevation(void) { return g_horizon_elevation; }
int32_t Road_GetCurve(void) { return g_current_curve; }
int Road_GetSpeedMPH(void) { return g_speed_mph; }

void Road_SetSpeedMPH(int mph)
{
    if (mph < 0) mph = 0;
    if (mph > 300) mph = 300;
    g_speed_mph = mph;
    g_speed_fp = (mph * 381) / 1000;
}

int Road_GetSegment(void)
{
    return Track_GetSegment(g_road_position);
}

/**
 * Render road into framebuffer (RGB565)
 */
void Road_Render(uint16_t *fb)
{
    /* Average curve and elevation over several segments */
    int32_t avg_curve = 0;
    int32_t avg_elevation = 0;
    for (int i = 0; i < 10; i++) {
        int seg_idx = Track_GetSegment(g_road_position + (i * SEGMENT_LENGTH_FP));
        avg_curve += g_track[seg_idx].curve_fp;
        avg_elevation += g_track[seg_idx].elevation;
    }
    avg_curve /= 10;
    avg_elevation /= 10;

    /* Interpolate curve for smooth transitions */
    int current_seg = Track_GetSegment(g_road_position);
    int next_seg = (current_seg + 1) % TRACK_LENGTH;
    int32_t seg_frac = (g_road_position % SEGMENT_LENGTH_FP) * 256 / SEGMENT_LENGTH_FP;
    int32_t cur_curve = g_track[current_seg].curve_fp;
    int32_t next_curve = g_track[next_seg].curve_fp;
    g_current_curve = cur_curve + ((next_curve - cur_curve) * seg_frac / 256);

    /* Smooth horizon offset */
    static int32_t smooth_offset = 0;
    static int32_t smooth_elevation = 0;
    int32_t target_offset = (-avg_curve * 12) >> 7;  /* Scaled for smaller screen */
    int32_t target_elevation = avg_elevation * 5;
    smooth_offset += (target_offset - smooth_offset) / 8;
    smooth_elevation += (target_elevation - smooth_elevation) / 8;

    g_horizon_parallax = smooth_offset;
    g_horizon_elevation = smooth_elevation;

    int horizon_y = Road_GetHorizonY();

    /* Render sky gradient or raster bars above horizon */
    Raster_Render(fb, horizon_y);

    /* Accumulated curve offset */
    int32_t curve_x = 0;

    /* Render road from horizon down */
    for (int y = horizon_y; y < ROAD_BOTTOM_Y; y++) {
        uint16_t *line = fb + (y * LCD_WIDTH);

        int screen_dist = y - horizon_y;
        if (screen_dist < 1) screen_dist = 1;

        int32_t Z = CAMERA_HEIGHT_FP / screen_dist;
        int32_t world_z = g_road_position + Z;

        int seg_idx = Track_GetSegment(world_z);
        const TrackSegment *seg = &g_track[seg_idx];

        curve_x += seg->curve_fp;

        int32_t Z_scrolled = Z + g_road_z_offset;
        int stripe = (Z_scrolled / STRIPE_WIDTH_FP) & 1;

        int half_width = (ROAD_HALF_WIDTH * screen_dist * 256) / CAMERA_HEIGHT_FP;
        int rumble_w = (RUMBLE_WIDTH * screen_dist * 256) / CAMERA_HEIGHT_FP;
        int center_w = (CENTER_LINE_WIDTH * screen_dist * 256) / CAMERA_HEIGHT_FP;
        if (center_w < 1) center_w = 1;

        int x_offset = (curve_x * screen_dist) >> 15;
        int road_center = ROAD_CENTER_X + x_offset;

        if (road_center < 60) road_center = 60;
        if (road_center > 420) road_center = 420;

        int road_left = road_center - half_width;
        int road_right = road_center + half_width;
        int rumble_left_start = road_left - rumble_w;
        int rumble_right_end = road_right + rumble_w;

        uint16_t grass_color = stripe ? GRASS_GREEN_LIGHT : GRASS_GREEN_DARK;
        uint16_t rumble_color = stripe ? RUMBLE_RED : RUMBLE_WHITE;
        uint16_t road_color = stripe ? ROAD_GRAY_LIGHT : ROAD_GRAY_DARK;

        /* Clamp to screen bounds */
        if (rumble_left_start < 0) rumble_left_start = 0;
        if (rumble_right_end > LCD_WIDTH) rumble_right_end = LCD_WIDTH;
        if (road_left < 0) road_left = 0;
        if (road_right > LCD_WIDTH) road_right = LCD_WIDTH;

        /* 32-bit patterns for faster fills */
        uint32_t grass32 = (grass_color << 16) | grass_color;
        uint32_t rumble32 = (rumble_color << 16) | rumble_color;
        uint32_t road32 = (road_color << 16) | road_color;

        int x = 0;

        /* Left grass */
        uint32_t *line32 = (uint32_t *)line;
        int end32 = rumble_left_start / 2;
        for (; x < end32; x++) {
            line32[x] = grass32;
        }
        x *= 2;
        for (; x < rumble_left_start; x++) {
            line[x] = grass_color;
        }

        /* Left rumble */
        end32 = road_left / 2;
        for (; x / 2 < end32; x += 2) {
            line32[x / 2] = rumble32;
        }
        for (; x < road_left; x++) {
            line[x] = rumble_color;
        }

        /* Road */
        end32 = road_right / 2;
        for (; x / 2 < end32; x += 2) {
            line32[x / 2] = road32;
        }
        for (; x < road_right; x++) {
            line[x] = road_color;
        }

        /* Right rumble */
        end32 = rumble_right_end / 2;
        for (; x / 2 < end32; x += 2) {
            line32[x / 2] = rumble32;
        }
        for (; x < rumble_right_end; x++) {
            line[x] = rumble_color;
        }

        /* Right grass */
        end32 = LCD_WIDTH / 2;
        for (; x / 2 < end32; x += 2) {
            line32[x / 2] = grass32;
        }

        /* Center dashed line */
        if (stripe == 0) {
            int center_left = road_center - center_w;
            int center_right = road_center + center_w;
            if (center_left >= road_left && center_right <= road_right &&
                center_left >= 0 && center_right < LCD_WIDTH) {
                for (int cx = center_left; cx < center_right; cx++) {
                    line[cx] = CENTER_WHITE;
                }
            }
        }
    }
}

/**
 * Get road center X position at a given screen Y
 */
int Road_GetCenterX(int screen_y)
{
    int horizon_y = Road_GetHorizonY();
    if (screen_y <= horizon_y) return ROAD_CENTER_X;

    int32_t curve_x = 0;

    for (int y = horizon_y; y <= screen_y; y++) {
        int screen_dist = y - horizon_y;
        if (screen_dist < 1) screen_dist = 1;

        int32_t Z = CAMERA_HEIGHT_FP / screen_dist;
        int32_t world_z = g_road_position + Z;

        int seg_idx = Track_GetSegment(world_z);
        const TrackSegment *seg = &g_track[seg_idx];

        curve_x += seg->curve_fp;
    }

    int screen_dist = screen_y - horizon_y;
    int x_offset = (curve_x * screen_dist) >> 15;
    int road_center = ROAD_CENTER_X + x_offset;

    if (road_center < 60) road_center = 60;
    if (road_center > 420) road_center = 420;

    return road_center;
}

int32_t Road_GetPosition(void)
{
    return g_road_position << 8;
}
