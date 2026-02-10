/*
 * Mandelbrot Set Renderer with Auto-Zoom Animation
 * Ported from STM32H7 to i.MX RT1060-EVK
 *
 * Optimized for 480x272 LCD at 60 FPS using:
 * - Q16.16 fixed-point arithmetic
 * - ITCM placement for hot path
 * - PXP hardware scaler for 2x upscaling
 * - Renders at 240x136, scales to 480x272
 */

#include "mandelbrot.h"
#include "lcd_driver.h"
#include "fsl_pxp.h"
#include "fsl_cache.h"
#include <stdint.h>
#include <string.h>

/* Uncomment to enable frame pacing (caps at 60 FPS) */
/* #define ENABLE_FRAME_PACING */

#ifdef ENABLE_FRAME_PACING
#include "fsl_gpt.h"
extern uint32_t Timer_GetUs(void);
#define FRAME_TIME_US 16667
static uint32_t s_frameStartTime = 0;
#endif

/* Q16.16 fixed-point format */
typedef int32_t fixed_t;

#define FIXED_SHIFT 16
#define FIXED_ONE (1 << FIXED_SHIFT)

/* Convert float to fixed-point */
static inline fixed_t float_to_fixed(float f) {
    return (fixed_t)(f * FIXED_ONE);
}

/* Render at half resolution, PXP scales to full */
#define RENDER_WIDTH  (LCD_WIDTH / 2)   /* 240 */
#define RENDER_HEIGHT (LCD_HEIGHT / 2)  /* 136 */
#define SCREEN_WIDTH  RENDER_WIDTH
#define SCREEN_HEIGHT RENDER_HEIGHT

/* Half-resolution render buffer in SDRAM (after LCD framebuffers) */
#define RENDER_BUFFER_ADDR  0x80100000
#define RENDER_BUFFER_SIZE  (RENDER_WIDTH * RENDER_HEIGHT * 2)
static uint16_t *s_renderBuffer = (uint16_t *)RENDER_BUFFER_ADDR;

/* PXP completion flag */
static volatile bool s_pxpDone = false;

/* Visual effects */
#define USE_ROTATION     /* Enable rotation around center */
#define USE_COLOR_CYCLE  /* Enable color palette cycling */

/* Rotation lookup tables (64 entries for smooth rotation) */
#define ROTATION_STEPS 64

/* Sin/Cos lookup table in Q15 format */
static const int32_t sin_table[ROTATION_STEPS] = {
    0, 6393, 12539, 18204, 23170, 27245, 30273, 32137,
    32767, 32137, 30273, 27245, 23170, 18204, 12539, 6393,
    0, -6393, -12539, -18204, -23170, -27245, -30273, -32137,
    -32767, -32137, -30273, -27245, -23170, -18204, -12539, -6393,
    0, 6393, 12539, 18204, 23170, 27245, 30273, 32137,
    32767, 32137, 30273, 27245, 23170, 18204, 12539, 6393,
    0, -6393, -12539, -18204, -23170, -27245, -30273, -32137,
    -32767, -32137, -30273, -27245, -23170, -18204, -12539, -6393
};

static const int32_t cos_table[ROTATION_STEPS] = {
    32767, 32137, 30273, 27245, 23170, 18204, 12539, 6393,
    0, -6393, -12539, -18204, -23170, -27245, -30273, -32137,
    -32767, -32137, -30273, -27245, -23170, -18204, -12539, -6393,
    0, 6393, 12539, 18204, 23170, 27245, 30273, 32137,
    32767, 32137, 30273, 27245, 23170, 18204, 12539, 6393,
    0, -6393, -12539, -18204, -23170, -27245, -30273, -32137,
    -32767, -32137, -30273, -27245, -23170, -18204, -12539, -6393,
    0, 6393, 12539, 18204, 23170, 27245, 30273, 32137
};

/* Rotation state */
static uint32_t rotation_index = 0;

/* Color palette (16-bit RGB565) */
static const uint16_t mandelbrot_palette[16] = {
    0x0000,  /* 0: Black (in set) */
    0x001F,  /* 1: Blue */
    0x003F,  /* 2: Deeper Blue */
    0x07E0,  /* 3: Green */
    0x07FF,  /* 4: Cyan */
    0xFFE0,  /* 5: Yellow */
    0xFD20,  /* 6: Orange */
    0xF800,  /* 7: Red */
    0xF81F,  /* 8: Magenta */
    0x780F,  /* 9: Purple */
    0xC618,  /* 10: Light Grey */
    0xFFFF,  /* 11: White */
    0xFD20,  /* 12: Orange */
    0x07FF,  /* 13: Cyan */
    0x001F,  /* 14: Blue */
    0xF81F,  /* 15: Magenta */
};

/* Animation state */
static float zoom_level = 1.0f;
static float center_x = -0.5f;
static float center_y = 0.0f;
static uint32_t frame_number = 0;
static uint32_t frames_since_reset = 0;

#ifdef USE_COLOR_CYCLE
static uint32_t color_offset = 0;
#endif

/* Animation parameters - tuned for 480x272 at 60 FPS */
#define ZOOM_SPEED 1.012f           /* Slower zoom for larger screen */
#define MAX_ZOOM 5000.0f            /* Reset after this zoom level */
#define FRAMES_PER_LOCATION 300     /* Reset zoom after this many frames */
#define MANDELBROT_ITERATIONS 32    /* Reduced for 60 FPS on larger screen */

/*
 * Calculate Mandelbrot iteration count using fixed-point math
 * Uses ARM DSP instructions: smull for 32x32->64 multiply
 */
__attribute__((section("CodeQuickAccess"), __noinline__, hot, optimize("O3")))
static uint32_t mandelbrot_iterations(fixed_t cx, fixed_t cy)
{
    register int32_t zx = 0;
    register int32_t zy = 0;
    register int32_t zx2 = 0;
    register int32_t zy2 = 0;
    register uint32_t iter = 0;
    register int32_t lo, hi;

    /* Escape radius = 4.0 in fixed-point (0x40000) */
    const int32_t escape_radius = (4 << FIXED_SHIFT);

    while (iter < MANDELBROT_ITERATIONS) {
        if ((zx2 + zy2) >= escape_radius) break;

        /* zy = 2*zx*zy + cy  (note: zx*zy >> 15 = 2*zx*zy >> 16) */
        __asm volatile("smull %0, %1, %2, %3" : "=r"(lo), "=r"(hi) : "r"(zx), "r"(zy));
        /* Extract bits [47:15] for result >> 15 using barrel shifter */
        zy = (hi << 17) | ((uint32_t)lo >> 15);
        zy += cy;

        /* zx = zx2 - zy2 + cx */
        zx = zx2 - zy2 + cx;

        /* zx2 = zx * zx >> 16 */
        __asm volatile("smull %0, %1, %2, %3" : "=r"(lo), "=r"(hi) : "r"(zx), "r"(zx));
        zx2 = (hi << 16) | ((uint32_t)lo >> 16);

        /* zy2 = zy * zy >> 16 */
        __asm volatile("smull %0, %1, %2, %3" : "=r"(lo), "=r"(hi) : "r"(zy), "r"(zy));
        zy2 = (hi << 16) | ((uint32_t)lo >> 16);

        iter++;
    }

    return iter;
}

/* PXP interrupt handler */
void PXP_IRQHandler(void)
{
    PXP_ClearStatusFlags(PXP, kPXP_CompleteFlag);
    s_pxpDone = true;
}

void Mandelbrot_Init(void)
{
    zoom_level = 1.0f;
    center_x = -0.5f;
    center_y = 0.0f;
    frame_number = 0;
    frames_since_reset = 0;
#ifdef USE_ROTATION
    rotation_index = 0;
#endif
#ifdef USE_COLOR_CYCLE
    color_offset = 0;
#endif

    /* Clear render buffer to black - SDRAM may have garbage on first boot */
    memset(s_renderBuffer, 0, RENDER_BUFFER_SIZE);
    DCACHE_CleanByRange((uint32_t)s_renderBuffer, RENDER_BUFFER_SIZE);

    /* Initialize PXP for 2x upscaling */
    PXP_Init(PXP);

    /* Configure PXP output - full LCD resolution */
    pxp_output_buffer_config_t outputConfig = {
        .pixelFormat = kPXP_OutputPixelFormatRGB565,
        .interlacedMode = kPXP_OutputProgressive,
        .buffer0Addr = 0,  /* Set per-frame */
        .buffer1Addr = 0,
        .pitchBytes = LCD_WIDTH * 2,
        .width = LCD_WIDTH,
        .height = LCD_HEIGHT,
    };
    PXP_SetOutputBufferConfig(PXP, &outputConfig);

    /* Configure PXP process surface (input) - half resolution */
    pxp_ps_buffer_config_t psConfig = {
        .pixelFormat = kPXP_PsPixelFormatRGB565,
        .swapByte = false,  /* No swap - palette is pre-swapped */
        .bufferAddr = (uint32_t)s_renderBuffer,
        .bufferAddrU = 0,
        .bufferAddrV = 0,
        .pitchBytes = RENDER_WIDTH * 2,
    };
    PXP_SetProcessSurfaceBufferConfig(PXP, &psConfig);

    /* Set scaler: 240x136 -> 480x272 (2x upscale) */
    PXP_SetProcessSurfaceScaler(PXP, RENDER_WIDTH, RENDER_HEIGHT, LCD_WIDTH, LCD_HEIGHT);

    /* Set process surface position to cover entire output */
    PXP_SetProcessSurfacePosition(PXP, 0, 0, LCD_WIDTH - 1, LCD_HEIGHT - 1);

    /* Disable alpha surface */
    PXP_SetAlphaSurfacePosition(PXP, 0xFFFF, 0xFFFF, 0, 0);

    /* CRITICAL: Bypass CSC1 - we're using RGB565, not YUV */
    PXP_EnableCsc1(PXP, false);

    /* Enable PXP interrupt */
    PXP_EnableInterrupts(PXP, kPXP_CompleteInterruptEnable);
    EnableIRQ(PXP_IRQn);
}

/*
 * Render one frame at half resolution, then PXP scale to full
 */
__attribute__((section("CodeQuickAccess"), __noinline__))
void Mandelbrot_Render(uint16_t* buffer)
{
#ifdef ENABLE_FRAME_PACING
    /* Frame pacing: wait until minimum frame time has elapsed from previous frame.
     * This prevents running faster than 60 FPS which can cause tearing artifacts
     * when the rendering completes much faster than the LCD refresh rate. */
    if (s_frameStartTime != 0) {
        uint32_t elapsed;
        do {
            elapsed = Timer_GetUs() - s_frameStartTime;
        } while (elapsed < FRAME_TIME_US);
    }
    s_frameStartTime = Timer_GetUs();
#endif

    /* Update zoom animation */
    zoom_level *= ZOOM_SPEED;
    frames_since_reset++;

#ifdef USE_ROTATION
    rotation_index = (rotation_index + 1) % ROTATION_STEPS;
#endif

#ifdef USE_COLOR_CYCLE
    color_offset = (color_offset + 1) % 16;
#endif

    /* Reset zoom when too deep or after timeout */
    if (zoom_level > MAX_ZOOM || frames_since_reset >= FRAMES_PER_LOCATION) {
        zoom_level = 1.0f;
        frames_since_reset = 0;
        frame_number++;
        switch (frame_number % 4) {
            case 0: center_x = -0.5f;   center_y = 0.0f;    break;
            case 1: center_x = -0.75f;  center_y = 0.1f;    break;
            case 2: center_x = -0.8f;   center_y = 0.156f;  break;
            case 3: center_x = 0.285f;  center_y = 0.01f;   break;
        }
    }

    /* Calculate viewport bounds for half-resolution render */
    float scale = 2.5f / zoom_level;
    float aspect = (float)RENDER_WIDTH / (float)RENDER_HEIGHT;

    float x_min_f = center_x - (scale * aspect);
    float x_max_f = center_x + (scale * aspect);
    float y_min_f = center_y - scale;
    float y_max_f = center_y + scale;

    /* Convert to fixed-point for fast per-pixel calculation */
    fixed_t x_min = float_to_fixed(x_min_f);
    fixed_t y_min = float_to_fixed(y_min_f);
    fixed_t x_step = float_to_fixed((x_max_f - x_min_f) / RENDER_WIDTH);
    fixed_t y_step = float_to_fixed((y_max_f - y_min_f) / RENDER_HEIGHT);

#ifdef USE_ROTATION
    int32_t sin_val = sin_table[rotation_index];
    int32_t cos_val = cos_table[rotation_index];
    fixed_t center_x_fixed = float_to_fixed(center_x);
    fixed_t center_y_fixed = float_to_fixed(center_y);
#endif

    /* Render Mandelbrot to half-resolution buffer */
    /* Render to half-resolution buffer using 64-bit stores */
    uint32_t *buf32 = (uint32_t *)s_renderBuffer;
    fixed_t cy = y_min;

    for (int y = 0; y < RENDER_HEIGHT; y++) {
        fixed_t cx = x_min;

        /* Process 4 pixels at a time for 64-bit stores */
        for (int x = 0; x < RENDER_WIDTH; x += 4) {
            uint32_t colors[4];

            /* Calculate 4 consecutive pixels */
            for (int i = 0; i < 4; i++) {
                fixed_t px_cx = cx;
                uint32_t iter;

#ifdef USE_ROTATION
                /* Apply rotation around center point using smull + barrel shifter */
                fixed_t dx = px_cx - center_x_fixed;
                fixed_t dy = cy - center_y_fixed;

                int32_t lo, hi, t1, t2;

                /* rotated_cx = dx*cos - dy*sin + center_x */
                __asm volatile("smull %0, %1, %2, %3" : "=r"(lo), "=r"(hi) : "r"(dx), "r"(cos_val));
                t1 = (hi << 17) | ((uint32_t)lo >> 15);
                __asm volatile("smull %0, %1, %2, %3" : "=r"(lo), "=r"(hi) : "r"(dy), "r"(sin_val));
                t2 = (hi << 17) | ((uint32_t)lo >> 15);
                fixed_t rotated_cx = t1 - t2 + center_x_fixed;

                /* rotated_cy = dx*sin + dy*cos + center_y */
                __asm volatile("smull %0, %1, %2, %3" : "=r"(lo), "=r"(hi) : "r"(dx), "r"(sin_val));
                t1 = (hi << 17) | ((uint32_t)lo >> 15);
                __asm volatile("smull %0, %1, %2, %3" : "=r"(lo), "=r"(hi) : "r"(dy), "r"(cos_val));
                t2 = (hi << 17) | ((uint32_t)lo >> 15);
                fixed_t rotated_cy = t1 + t2 + center_y_fixed;

                iter = mandelbrot_iterations(rotated_cx, rotated_cy);
#else
                iter = mandelbrot_iterations(px_cx, cy);
#endif

                /* Map to color palette */
                if (iter == MANDELBROT_ITERATIONS) {
                    colors[i] = LCD_COLOR_BLACK;
                } else {
#ifdef USE_COLOR_CYCLE
                    colors[i] = mandelbrot_palette[(iter + color_offset) & 0x0F];
#else
                    colors[i] = mandelbrot_palette[iter & 0x0F];
#endif
                }

                cx += x_step;
            }

            /* Pack 4 pixels into two 32-bit words and write with strd */
            uint32_t word0 = colors[0] | (colors[1] << 16);
            uint32_t word1 = colors[2] | (colors[3] << 16);
            __asm volatile("strd %0, %1, [%2]" : : "r"(word0), "r"(word1), "r"(buf32) : "memory");
            buf32 += 2;
        }

        cy += y_step;
    }

    /* Flush render buffer to SDRAM before PXP reads it */
    DCACHE_CleanByRange((uint32_t)s_renderBuffer, RENDER_BUFFER_SIZE);

    /* Set PXP output to the LCD back buffer */
    PXP_SetOutputBufferConfig(PXP, &(pxp_output_buffer_config_t){
        .pixelFormat = kPXP_OutputPixelFormatRGB565,
        .interlacedMode = kPXP_OutputProgressive,
        .buffer0Addr = (uint32_t)buffer,
        .buffer1Addr = 0,
        .pitchBytes = LCD_WIDTH * 2,
        .width = LCD_WIDTH,
        .height = LCD_HEIGHT,
    });

    /* Start PXP scaling operation */
    s_pxpDone = false;
    PXP_Start(PXP);

    /* Wait for PXP to complete */
    while (!s_pxpDone) {
        __WFI();
    }

    /* Ensure PXP writes are fully committed to SDRAM before LCD reads */
    __DSB();  /* Data Synchronization Barrier - wait for all bus transactions */

    /* CRITICAL: Invalidate CPU cache for the LCD buffer to prevent stale cache
     * lines from being written back to memory (by CleanByRange in LCD_SwapBuffers).
     * PXP writes directly to SDRAM via DMA, bypassing CPU cache. If we don't
     * invalidate, the cache might contain old data that would overwrite PXP output. */
    DCACHE_InvalidateByRange((uint32_t)buffer, LCD_WIDTH * LCD_HEIGHT * 2);
}

float Mandelbrot_GetZoom(void)
{
    return zoom_level;
}

uint32_t Mandelbrot_GetFrame(void)
{
    return frame_number;
}
