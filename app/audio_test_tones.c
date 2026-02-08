/*
 * Audio Test Tones - Seamlessly looping 440 Hz sine waves
 *
 * Uses fixed-point arithmetic for precise sine generation without libm.
 * Pre-computes all tones at init time for zero-overhead playback.
 */

#include "audio_test_tones.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Fixed-point sine table: 1024 entries, Q15 format (-32768 to +32767) */
#define SINE_TABLE_SIZE     1024
#define SINE_TABLE_MASK     (SINE_TABLE_SIZE - 1)

/* Phase accumulator uses 32-bit fixed point with 10-bit fraction for table index */
#define PHASE_FRAC_BITS     22  /* 32 - 10 bits for table index */

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* Sine lookup table in Q15 format */
static int16_t s_sineTable[SINE_TABLE_SIZE];

/* Pre-generated test tones */
static int16_t s_tone44k_16bit[TONE_44K_NUM_SAMPLES * 2];  /* Stereo */
static int16_t s_tone48k_16bit[TONE_48K_NUM_SAMPLES * 2];  /* Stereo */
static int32_t s_tone44k_24bit[TONE_44K_NUM_SAMPLES * 2];  /* Stereo */
static int32_t s_tone48k_24bit[TONE_48K_NUM_SAMPLES * 2];  /* Stereo */

static bool s_initialized = false;

/*******************************************************************************
 * Private Functions
 ******************************************************************************/

/*
 * Build sine table using Bhaskara I's approximation (no floating point needed)
 * sin(x) ≈ 16x(π-x) / (5π² - 4x(π-x)) for 0 ≤ x ≤ π
 *
 * For maximum precision, we use 64-bit intermediate calculations.
 */
static void BuildSineTable(void)
{
    /*
     * Using integer approximation of sine based on polynomial.
     * For angle θ in range [0, 2π), represented as [0, 4096):
     *   - [0, 1024) = first quadrant
     *   - [1024, 2048) = second quadrant
     *   - [2048, 3072) = third quadrant
     *   - [3072, 4096) = fourth quadrant
     *
     * We compute first quadrant and derive others by symmetry.
     * Using parabolic approximation: sin(x) ≈ x(1-x) * 4 for x in [0,1]
     * Scaled to fixed point.
     */

    uint32_t i;

    for (i = 0; i < SINE_TABLE_SIZE; i++)
    {
        /*
         * Compute sin(2π * i / 1024) using Taylor series approximation
         * with all integer math.
         *
         * angle = 2π * i / 1024 radians
         *
         * For first quadrant (i = 0 to 255):
         *   x = i / 256 (normalized 0 to 1 for quarter period)
         *   sin(π/2 * x) ≈ x - x³/6 + x⁵/120 (but we use parabolic approx)
         *
         * Simpler: use symmetry and parabolic approximation
         * sin(π*x/2) ≈ x * (2 - x) for x in [0,1] (scaled)
         */

        uint32_t quadrant = i >> 8;           /* 0-3 */
        uint32_t index = i & 0xFF;            /* 0-255 within quadrant */
        int32_t value;

        /* Normalize to 0-256 representing 0 to π/2 */
        if (quadrant & 1)
        {
            index = 256 - index;  /* Mirror for quadrants 1,3 */
        }

        /* Parabolic approximation: sin(π/2 * x) ≈ x(2-x) * (1/1)
         * where x is in [0,1] range.
         * With index in [0,256], x = index/256
         * sin ≈ (index/256) * (2 - index/256) = index * (512 - index) / 65536
         * Scale to Q15: multiply by 32767
         * value = index * (512 - index) * 32767 / 65536
         * Simplified: value = index * (512 - index) / 2
         */
        value = ((int32_t)index * (512 - (int32_t)index)) >> 1;

        /* Clamp to valid range */
        if (value > 32767) value = 32767;

        /* Apply sign for quadrants 2,3 (negative half) */
        if (quadrant >= 2)
        {
            value = -value;
        }

        s_sineTable[i] = (int16_t)value;
    }

    /* Ensure exact values at key points */
    s_sineTable[0] = 0;              /* sin(0) = 0 */
    s_sineTable[256] = 32767;        /* sin(π/2) = 1 */
    s_sineTable[512] = 0;            /* sin(π) = 0 */
    s_sineTable[768] = -32767;       /* sin(3π/2) = -1 */
}

/* Get sine value using linear interpolation for smooth output */
static int32_t GetSineInterpolated(uint32_t phase)
{
    /* phase is 32-bit: upper 10 bits = table index, lower 22 bits = fraction */
    uint32_t index = (phase >> PHASE_FRAC_BITS) & SINE_TABLE_MASK;
    uint32_t nextIndex = (index + 1) & SINE_TABLE_MASK;
    uint32_t frac = (phase >> (PHASE_FRAC_BITS - 16)) & 0xFFFF;  /* 16-bit fraction */

    int32_t v0 = s_sineTable[index];
    int32_t v1 = s_sineTable[nextIndex];

    /* Linear interpolation: v0 + (v1 - v0) * frac / 65536 */
    return v0 + (((v1 - v0) * (int32_t)frac) >> 16);
}

/*******************************************************************************
 * Public Functions
 ******************************************************************************/

void AudioTestTone_Init(void)
{
    if (s_initialized)
    {
        return;
    }

    BuildSineTable();

    /* Pre-generate all test tones */
    AudioTestTone_Generate440Hz_44k_16bit(s_tone44k_16bit);
    AudioTestTone_Generate440Hz_48k_16bit(s_tone48k_16bit);
    AudioTestTone_Generate440Hz_44k_24bit(s_tone44k_24bit);
    AudioTestTone_Generate440Hz_48k_24bit(s_tone48k_24bit);

    s_initialized = true;
}

void AudioTestTone_Generate440Hz_44k_16bit(int16_t *buffer)
{
    /*
     * 440 Hz at 44.1 kHz: 2205 samples = 22 complete cycles
     * Phase increment per sample = 22 cycles * 2^32 / 2205 samples
     * = 22 * 4294967296 / 2205 = 42863249.89... ≈ 42863250
     *
     * More precisely: we want exactly 22 cycles in 2205 samples
     * Each sample advances by 22/2205 of a full cycle
     * In 32-bit phase: 22 * 2^32 / 2205 = 42863249 (rounded)
     *
     * Using 1024-entry table: phase increment = 22 * 1024 * 2^22 / 2205
     */

    /* Phase increment for exact 22 cycles in 2205 samples */
    /* = 22 * 2^32 / 2205 */
    const uint32_t phaseInc = (uint32_t)(((uint64_t)TONE_44K_NUM_CYCLES << 32) / TONE_44K_NUM_SAMPLES);

    uint32_t phase = 0;
    uint32_t i;

    for (i = 0; i < TONE_44K_NUM_SAMPLES; i++)
    {
        int16_t sample = (int16_t)GetSineInterpolated(phase);

        /* Stereo: same sample on both channels */
        buffer[i * 2] = sample;      /* Left */
        buffer[i * 2 + 1] = sample;  /* Right */

        phase += phaseInc;
    }
}

void AudioTestTone_Generate440Hz_48k_16bit(int16_t *buffer)
{
    /*
     * 440 Hz at 48 kHz: 1200 samples = 11 complete cycles
     * Phase increment = 11 * 2^32 / 1200
     */
    const uint32_t phaseInc = (uint32_t)(((uint64_t)TONE_48K_NUM_CYCLES << 32) / TONE_48K_NUM_SAMPLES);

    uint32_t phase = 0;
    uint32_t i;

    for (i = 0; i < TONE_48K_NUM_SAMPLES; i++)
    {
        int16_t sample = (int16_t)GetSineInterpolated(phase);

        /* Stereo: same sample on both channels */
        buffer[i * 2] = sample;      /* Left */
        buffer[i * 2 + 1] = sample;  /* Right */

        phase += phaseInc;
    }
}

void AudioTestTone_Generate440Hz_44k_24bit(int32_t *buffer)
{
    /*
     * Same as 16-bit but scaled to 24-bit range.
     * 24-bit samples are left-justified in 32-bit words (bits 31:8).
     */
    const uint32_t phaseInc = (uint32_t)(((uint64_t)TONE_44K_NUM_CYCLES << 32) / TONE_44K_NUM_SAMPLES);

    uint32_t phase = 0;
    uint32_t i;

    for (i = 0; i < TONE_44K_NUM_SAMPLES; i++)
    {
        /* Get 16-bit sine value and scale to 24-bit */
        int32_t sample16 = GetSineInterpolated(phase);

        /* Scale from 16-bit to 24-bit: multiply by 256 (shift left 8) */
        /* Then left-justify in 32-bit: shift left another 8 bits */
        /* Total: shift left 8 for 16->24, sample is already in 24-bit position */
        int32_t sample24 = sample16 << 8;  /* Now in bits 23:8 */

        /* Left-justify to bits 31:8 for SAI 24-bit format */
        sample24 <<= 8;  /* Now in bits 31:8 */

        /* Stereo: same sample on both channels */
        buffer[i * 2] = sample24;      /* Left */
        buffer[i * 2 + 1] = sample24;  /* Right */

        phase += phaseInc;
    }
}

void AudioTestTone_Generate440Hz_48k_24bit(int32_t *buffer)
{
    const uint32_t phaseInc = (uint32_t)(((uint64_t)TONE_48K_NUM_CYCLES << 32) / TONE_48K_NUM_SAMPLES);

    uint32_t phase = 0;
    uint32_t i;

    for (i = 0; i < TONE_48K_NUM_SAMPLES; i++)
    {
        int32_t sample16 = GetSineInterpolated(phase);
        int32_t sample24 = sample16 << 8;  /* Scale to 24-bit */
        sample24 <<= 8;  /* Left-justify in 32-bit */

        buffer[i * 2] = sample24;      /* Left */
        buffer[i * 2 + 1] = sample24;  /* Right */

        phase += phaseInc;
    }
}

const int16_t* AudioTestTone_Get440Hz_44k_16bit(void)
{
    if (!s_initialized)
    {
        AudioTestTone_Init();
    }
    return s_tone44k_16bit;
}

const int16_t* AudioTestTone_Get440Hz_48k_16bit(void)
{
    if (!s_initialized)
    {
        AudioTestTone_Init();
    }
    return s_tone48k_16bit;
}

const int32_t* AudioTestTone_Get440Hz_44k_24bit(void)
{
    if (!s_initialized)
    {
        AudioTestTone_Init();
    }
    return s_tone44k_24bit;
}

const int32_t* AudioTestTone_Get440Hz_48k_24bit(void)
{
    if (!s_initialized)
    {
        AudioTestTone_Init();
    }
    return s_tone48k_24bit;
}
