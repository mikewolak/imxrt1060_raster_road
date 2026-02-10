/**
 * sprite.c - Sprite System for RGB565
 * Ported from STM32H7 L8 to i.MX RT1060 RGB565
 *
 * Bouncing balls with physics, scaled for 480x272
 */

#include "sprite.h"
#include "lcd_driver.h"

/* Physics constants */
#define BALL_GRAVITY    1
#define BALL_BOUNCE     85      /* Percent of velocity retained */
#define BALL_MAX_VY     10

/* 12x12 gradient ball - radial gradient with 3D highlight */
/* Values 0-5: 0=transparent, 1-5=shading levels (dark to bright) */
static const uint8_t ball_gradient_12x12[12 * 12] = {
    0,0,0,0,1,1,1,1,0,0,0,0,
    0,0,1,2,2,3,3,2,2,1,0,0,
    0,1,2,3,4,4,4,4,3,2,1,0,
    0,2,3,4,5,5,5,5,4,3,2,0,
    1,2,4,5,5,5,5,5,5,4,2,1,
    1,3,4,5,5,5,5,5,5,4,3,1,
    1,3,4,5,5,5,5,5,5,4,3,1,
    1,2,4,5,5,5,5,5,5,4,2,1,
    0,2,3,4,5,5,5,5,4,3,2,0,
    0,1,2,3,4,4,4,4,3,2,1,0,
    0,0,1,2,2,3,3,2,2,1,0,0,
    0,0,0,0,1,1,1,1,0,0,0,0,
};

#define BALL_SIZE 12

/* RGB565 base colors for balls */
static const uint16_t base_colors_rgb565[NUM_BALL_COLORS] = {
    0xF800,  /* Red */
    0xFC00,  /* Orange */
    0xFFE0,  /* Yellow */
    0x07E0,  /* Green */
    0x07FF,  /* Cyan */
    0x041F,  /* Blue */
    0xF81F,  /* Magenta */
    0xFFFF,  /* White */
};

/* Pre-computed color gradients for each ball color (5 shades each) */
static uint16_t color_gradients[NUM_BALL_COLORS][5];

/* Sprite state */
typedef struct {
    int16_t x, y;       /* Position */
    int16_t vx, vy;     /* Velocity */
    uint8_t color_idx;  /* 0-7 */
    uint8_t enabled;
} ball_t;

static ball_t balls[NUM_ACTIVE_SPRITES];

/**
 * Build gradient shades for a color
 */
static void build_gradient(int color_idx, uint16_t base)
{
    /* Extract RGB565 components */
    int r = (base >> 11) & 0x1F;
    int g = (base >> 5) & 0x3F;
    int b = base & 0x1F;

    /* Generate 5 shades from dark (20%) to bright (100%) */
    int brightness_levels[5] = {51, 102, 153, 204, 255};

    for (int i = 0; i < 5; i++) {
        int br = brightness_levels[i];
        int sr = (r * br) / 255;
        int sg = (g * br) / 255;
        int sb = (b * br) / 255;
        color_gradients[color_idx][i] = (sr << 11) | (sg << 5) | sb;
    }
}

/**
 * Initialize sprite system
 */
void Sprite_Init(void)
{
    /* Build color gradients */
    for (int i = 0; i < NUM_BALL_COLORS; i++) {
        build_gradient(i, base_colors_rgb565[i]);
    }

    /* Initialize balls with random-ish positions */
    for (int i = 0; i < NUM_ACTIVE_SPRITES; i++) {
        balls[i].x = (i * 71 + 20) % (LCD_WIDTH - BALL_SIZE - 20);
        balls[i].y = 30 + (i * 23) % 80;
        balls[i].vx = ((i * 7 + 3) % 5) - 2;  /* -2 to +2 */
        balls[i].vy = 0;
        balls[i].color_idx = i % NUM_BALL_COLORS;
        balls[i].enabled = 1;
    }
}

/**
 * Update sprite positions with physics
 */
void Sprite_Update(int floor_y, int32_t horizon_parallax)
{
    /* Scale floor for our screen */
    int dynamic_floor = floor_y;
    if (dynamic_floor < 60) dynamic_floor = 60;
    if (dynamic_floor > 250) dynamic_floor = 250;

    /* First pass: update positions */
    for (int i = 0; i < NUM_ACTIVE_SPRITES; i++) {
        if (!balls[i].enabled) continue;

        /* Apply gravity */
        balls[i].vy += BALL_GRAVITY;
        if (balls[i].vy > BALL_MAX_VY) balls[i].vy = BALL_MAX_VY;

        /* Update position */
        balls[i].x += balls[i].vx;
        balls[i].y += balls[i].vy;

        /* Bounce off walls */
        if (balls[i].x < 0) {
            balls[i].x = 0;
            balls[i].vx = -balls[i].vx;
        }
        if (balls[i].x >= LCD_WIDTH - BALL_SIZE) {
            balls[i].x = LCD_WIDTH - BALL_SIZE;
            balls[i].vx = -balls[i].vx;
        }

        /* Bounce off ceiling */
        if (balls[i].y < 30) {
            balls[i].y = 30;
            balls[i].vy = -balls[i].vy;
        }

        /* Bounce off floor (horizon) */
        if (balls[i].y >= dynamic_floor - BALL_SIZE) {
            balls[i].y = dynamic_floor - BALL_SIZE;
            balls[i].vy = -(balls[i].vy * BALL_BOUNCE) / 100;
        }
    }

    /* Second pass: ball-to-ball collisions */
    for (int i = 0; i < NUM_ACTIVE_SPRITES; i++) {
        if (!balls[i].enabled) continue;

        int cx_i = balls[i].x + BALL_SIZE / 2;
        int cy_i = balls[i].y + BALL_SIZE / 2;

        for (int j = i + 1; j < NUM_ACTIVE_SPRITES; j++) {
            if (!balls[j].enabled) continue;

            int cx_j = balls[j].x + BALL_SIZE / 2;
            int cy_j = balls[j].y + BALL_SIZE / 2;

            int dx = cx_j - cx_i;
            int dy = cy_j - cy_i;
            int dist_sq = dx * dx + dy * dy;
            int min_dist = BALL_SIZE;

            if (dist_sq < min_dist * min_dist && dist_sq > 0) {
                /* Simple collision response */
                int dist = 1;
                int temp = dist_sq;
                while (temp > 1) { dist++; temp >>= 2; }
                dist = (dist + min_dist) / 2;
                if (dist < 1) dist = 1;

                /* Normalize and apply impulse */
                int nx = (dx * 128) / dist;
                int ny = (dy * 128) / dist;

                int dvx = balls[i].vx - balls[j].vx;
                int dvy = balls[i].vy - balls[j].vy;
                int dvn = (dvx * nx + dvy * ny) / 128;

                if (dvn > 0) {
                    int impact = (dvn > 8) ? 8 : dvn;
                    balls[i].vx -= (nx * impact) / 128;
                    balls[i].vy -= (ny * impact) / 128;
                    balls[j].vx += (nx * impact) / 128;
                    balls[j].vy += (ny * impact) / 128;

                    /* Separate balls */
                    int overlap = min_dist - dist + 2;
                    if (overlap > 0) {
                        balls[i].x -= (nx * overlap / 2) / 128;
                        balls[i].y -= (ny * overlap / 2) / 128;
                        balls[j].x += (nx * overlap / 2) / 128;
                        balls[j].y += (ny * overlap / 2) / 128;
                    }
                }
            }
        }
    }

    /* Third pass: road curve influence */
    for (int i = 0; i < NUM_ACTIVE_SPRITES; i++) {
        if (!balls[i].enabled) continue;

        /* Centrifugal force from curves */
        balls[i].vx -= horizon_parallax / 32;

        /* Clamp velocity */
        if (balls[i].vx > 6) balls[i].vx = 6;
        if (balls[i].vx < -6) balls[i].vx = -6;

        /* Clamp position */
        if (balls[i].x < 0) balls[i].x = 0;
        if (balls[i].x > LCD_WIDTH - BALL_SIZE) balls[i].x = LCD_WIDTH - BALL_SIZE;
    }
}

/**
 * Render all sprites into RGB565 framebuffer
 */
void Sprite_Render(uint16_t *fb)
{
    for (int i = 0; i < NUM_ACTIVE_SPRITES; i++) {
        if (!balls[i].enabled) continue;

        ball_t *ball = &balls[i];
        uint16_t *gradient = color_gradients[ball->color_idx];

        /* Bounds check */
        int y_start = ball->y;
        int y_end = ball->y + BALL_SIZE;
        if (y_start >= LCD_HEIGHT || y_end <= 0) continue;
        if (y_start < 0) y_start = 0;
        if (y_end > LCD_HEIGHT) y_end = LCD_HEIGHT;

        int x_start = ball->x;
        int x_end = ball->x + BALL_SIZE;
        if (x_start >= LCD_WIDTH || x_end <= 0) continue;
        if (x_start < 0) x_start = 0;
        if (x_end > LCD_WIDTH) x_end = LCD_WIDTH;

        /* Render ball */
        for (int y = y_start; y < y_end; y++) {
            uint16_t *line = fb + (y * LCD_WIDTH);
            int sprite_row = y - ball->y;
            const uint8_t *row_data = ball_gradient_12x12 + (sprite_row * BALL_SIZE);

            for (int x = x_start; x < x_end; x++) {
                int sprite_x = x - ball->x;
                uint8_t shade = row_data[sprite_x];
                if (shade > 0) {
                    line[x] = gradient[shade - 1];
                }
            }
        }
    }
}
