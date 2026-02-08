/*
 * Audio Test Tones - Seamlessly looping 440 Hz sine waves
 *
 * Sample counts calculated for perfect loop points:
 *   44.1 kHz: 2205 samples = 22 complete cycles of 440 Hz
 *   48.0 kHz: 1200 samples = 11 complete cycles of 440 Hz
 *
 * Supports 16-bit and 24-bit (packed in 32-bit) formats
 */

#ifndef _AUDIO_TEST_TONES_H_
#define _AUDIO_TEST_TONES_H_

#include <stdint.h>
#include <stdbool.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* 440 Hz at 44.1 kHz: 2205 samples = 22 cycles (GCD(44100,440)=20, 44100/20=2205) */
#define TONE_44K_NUM_SAMPLES    2205U
#define TONE_44K_NUM_CYCLES     22U

/* 440 Hz at 48 kHz: 1200 samples = 11 cycles (GCD(48000,440)=40, 48000/40=1200) */
#define TONE_48K_NUM_SAMPLES    1200U
#define TONE_48K_NUM_CYCLES     11U

/* Full scale amplitudes */
#define FULL_SCALE_16BIT        32767
#define FULL_SCALE_24BIT        8388607

/*******************************************************************************
 * API
 ******************************************************************************/

#if defined(__cplusplus)
extern "C" {
#endif

/*!
 * @brief Generate 16-bit stereo 440 Hz sine wave for 44.1 kHz
 *
 * Generates exactly 2205 stereo samples (22 complete cycles).
 * Both channels contain identical full-scale sine wave.
 *
 * @param buffer Output buffer, must be at least 2205*2 int16_t (8820 bytes)
 */
void AudioTestTone_Generate440Hz_44k_16bit(int16_t *buffer);

/*!
 * @brief Generate 16-bit stereo 440 Hz sine wave for 48 kHz
 *
 * Generates exactly 1200 stereo samples (11 complete cycles).
 * Both channels contain identical full-scale sine wave.
 *
 * @param buffer Output buffer, must be at least 1200*2 int16_t (4800 bytes)
 */
void AudioTestTone_Generate440Hz_48k_16bit(int16_t *buffer);

/*!
 * @brief Generate 24-bit stereo 440 Hz sine wave for 44.1 kHz (packed in 32-bit)
 *
 * Generates exactly 2205 stereo samples (22 complete cycles).
 * 24-bit samples are left-justified in 32-bit words.
 * Both channels contain identical full-scale sine wave.
 *
 * @param buffer Output buffer, must be at least 2205*2 int32_t (17640 bytes)
 */
void AudioTestTone_Generate440Hz_44k_24bit(int32_t *buffer);

/*!
 * @brief Generate 24-bit stereo 440 Hz sine wave for 48 kHz (packed in 32-bit)
 *
 * Generates exactly 1200 stereo samples (11 complete cycles).
 * 24-bit samples are left-justified in 32-bit words.
 * Both channels contain identical full-scale sine wave.
 *
 * @param buffer Output buffer, must be at least 1200*2 int32_t (9600 bytes)
 */
void AudioTestTone_Generate440Hz_48k_24bit(int32_t *buffer);

/*!
 * @brief Get pointer to pre-generated 16-bit 44.1 kHz tone
 *
 * @return Pointer to static buffer containing the tone
 */
const int16_t* AudioTestTone_Get440Hz_44k_16bit(void);

/*!
 * @brief Get pointer to pre-generated 16-bit 48 kHz tone
 *
 * @return Pointer to static buffer containing the tone
 */
const int16_t* AudioTestTone_Get440Hz_48k_16bit(void);

/*!
 * @brief Get pointer to pre-generated 24-bit 44.1 kHz tone
 *
 * @return Pointer to static buffer containing the tone (left-justified in 32-bit)
 */
const int32_t* AudioTestTone_Get440Hz_44k_24bit(void);

/*!
 * @brief Get pointer to pre-generated 24-bit 48 kHz tone
 *
 * @return Pointer to static buffer containing the tone (left-justified in 32-bit)
 */
const int32_t* AudioTestTone_Get440Hz_48k_24bit(void);

/*!
 * @brief Initialize and pre-generate all test tones
 *
 * Call this once at startup to pre-compute all sine tables.
 */
void AudioTestTone_Init(void);

#if defined(__cplusplus)
}
#endif

#endif /* _AUDIO_TEST_TONES_H_ */
