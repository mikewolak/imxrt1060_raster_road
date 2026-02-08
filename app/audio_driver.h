/*
 * DMA-driven Audio Driver for WM8960 codec on i.MX RT1060 EVK
 * Supports 48kHz and 44.1kHz sample rates with runtime switching
 * Ring buffer sized for 60 FPS game audio
 */

#ifndef _AUDIO_DRIVER_H_
#define _AUDIO_DRIVER_H_

#include <stdint.h>
#include <stdbool.h>
#include "fsl_common.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Supported sample rates */
typedef enum {
    kAudioSampleRate_44100Hz = 44100,
    kAudioSampleRate_48000Hz = 48000,
} audio_sample_rate_t;

/* Supported bit widths */
typedef enum {
    kAudioBitWidth_16bit = 16,
    kAudioBitWidth_24bit = 24,
} audio_bit_width_t;

/* Audio buffer configuration for 60 FPS */
#define AUDIO_FRAME_RATE        60U
#define AUDIO_CHANNELS          2U      /* Stereo */
#define AUDIO_BIT_WIDTH         16U     /* 16-bit samples */
#define AUDIO_BYTES_PER_SAMPLE  (AUDIO_BIT_WIDTH / 8U)
#define AUDIO_BYTES_PER_FRAME   (AUDIO_BYTES_PER_SAMPLE * AUDIO_CHANNELS)

/* Samples per frame at each sample rate (for 60 FPS) */
#define AUDIO_SAMPLES_PER_FRAME_48K   (48000U / AUDIO_FRAME_RATE)  /* 800 samples */
#define AUDIO_SAMPLES_PER_FRAME_44K   (44100U / AUDIO_FRAME_RATE)  /* 735 samples */

/* Ring buffer size: hold enough frames to avoid underruns */
/* Using 4 frames worth of buffering at 48kHz (the larger rate) */
#define AUDIO_RING_BUFFER_FRAMES    4U
#define AUDIO_RING_BUFFER_SAMPLES   (AUDIO_SAMPLES_PER_FRAME_48K * AUDIO_RING_BUFFER_FRAMES)
#define AUDIO_RING_BUFFER_BYTES     (AUDIO_RING_BUFFER_SAMPLES * AUDIO_BYTES_PER_FRAME)

/* DMA ping-pong buffer size (half of ring buffer) */
#define AUDIO_DMA_BUFFER_SAMPLES    (AUDIO_SAMPLES_PER_FRAME_48K * 2U)
#define AUDIO_DMA_BUFFER_BYTES      (AUDIO_DMA_BUFFER_SAMPLES * AUDIO_BYTES_PER_FRAME)

/* Volume range: 0-100 */
#define AUDIO_VOLUME_MIN    0U
#define AUDIO_VOLUME_MAX    100U

/* Audio driver status */
typedef struct {
    uint32_t samplesPlayed;       /* Total samples played */
    uint32_t underrunCount;       /* Number of buffer underruns */
    uint32_t bufferLevel;         /* Current buffer fill level in samples */
    audio_sample_rate_t sampleRate;
    audio_bit_width_t bitWidth;
    bool isPlaying;
} audio_status_t;

/*******************************************************************************
 * API
 ******************************************************************************/

#if defined(__cplusplus)
extern "C" {
#endif

/*!
 * @brief Initialize the audio driver
 *
 * Sets up SAI1, DMA, and WM8960 codec for audio playback.
 * Default sample rate is 48kHz.
 *
 * @return kStatus_Success on success, error code otherwise
 */
status_t Audio_Init(void);

/*!
 * @brief Deinitialize the audio driver
 *
 * Stops playback and releases resources.
 */
void Audio_Deinit(void);

/*!
 * @brief Set the audio sample rate
 *
 * Can be called while playing - will take effect on next buffer boundary.
 *
 * @param sampleRate The target sample rate (44100 or 48000 Hz)
 * @return kStatus_Success on success, kStatus_InvalidArgument for unsupported rate
 */
status_t Audio_SetSampleRate(audio_sample_rate_t sampleRate);

/*!
 * @brief Get the current sample rate
 *
 * @return Current sample rate in Hz
 */
audio_sample_rate_t Audio_GetSampleRate(void);

/*!
 * @brief Set the audio bit width
 *
 * Must be called before Audio_Start(). Cannot be changed while playing.
 *
 * @param bitWidth The target bit width (16 or 24 bits)
 * @return kStatus_Success on success, kStatus_Fail if playing
 */
status_t Audio_SetBitWidth(audio_bit_width_t bitWidth);

/*!
 * @brief Get the current bit width
 *
 * @return Current bit width
 */
audio_bit_width_t Audio_GetBitWidth(void);

/*!
 * @brief Start audio playback
 *
 * Begins DMA transfer from ring buffer to SAI.
 * Buffer should be pre-filled before calling this.
 *
 * @return kStatus_Success on success
 */
status_t Audio_Start(void);

/*!
 * @brief Stop audio playback
 *
 * Stops DMA transfer. Buffer contents are preserved.
 */
void Audio_Stop(void);

/*!
 * @brief Check if audio is currently playing
 *
 * @return true if playing, false otherwise
 */
bool Audio_IsPlaying(void);

/*!
 * @brief Submit 16-bit audio samples to the ring buffer
 *
 * Copies stereo 16-bit samples to the ring buffer for playback.
 * Call this once per frame (60 times per second) with one frame's worth of samples.
 * Only valid when bit width is 16-bit.
 *
 * @param samples Pointer to interleaved stereo 16-bit samples (L, R, L, R, ...)
 * @param numSamples Number of stereo sample pairs to submit
 * @return Number of samples actually written (may be less if buffer full)
 */
uint32_t Audio_SubmitSamples(const int16_t *samples, uint32_t numSamples);

/*!
 * @brief Submit 24-bit audio samples to the ring buffer
 *
 * Copies stereo 24-bit samples to the ring buffer for playback.
 * Samples should be left-justified in 32-bit words.
 * Only valid when bit width is 24-bit.
 *
 * @param samples Pointer to interleaved stereo 32-bit samples (24-bit left-justified)
 * @param numSamples Number of stereo sample pairs to submit
 * @return Number of samples actually written (may be less if buffer full)
 */
uint32_t Audio_SubmitSamples24(const int32_t *samples, uint32_t numSamples);

/*!
 * @brief Get number of samples that can be written without blocking
 *
 * @return Number of stereo sample pairs that can be submitted
 */
uint32_t Audio_GetAvailableSpace(void);

/*!
 * @brief Get the expected samples per frame for current sample rate
 *
 * @return Number of stereo samples expected per 60 FPS frame
 */
uint32_t Audio_GetSamplesPerFrame(void);

/*!
 * @brief Set master volume
 *
 * @param volume Volume level 0-100
 * @return kStatus_Success on success
 */
status_t Audio_SetVolume(uint8_t volume);

/*!
 * @brief Get current volume
 *
 * @return Current volume level 0-100
 */
uint8_t Audio_GetVolume(void);

/*!
 * @brief Mute/unmute audio output
 *
 * @param mute true to mute, false to unmute
 */
void Audio_SetMute(bool mute);

/*!
 * @brief Get audio driver status
 *
 * @param status Pointer to status structure to fill
 */
void Audio_GetStatus(audio_status_t *status);

/*!
 * @brief Clear underrun counter and statistics
 */
void Audio_ClearStats(void);

/*!
 * @brief Set a direct tone source for seamless looping playback
 *
 * When set, the DMA callback copies directly from this tone buffer,
 * bypassing the ring buffer entirely. This guarantees no underruns
 * for test tone playback regardless of main loop timing.
 *
 * @param tone Pointer to stereo 16-bit samples (L, R, L, R, ...)
 * @param numSamples Number of stereo sample pairs in the tone
 */
void Audio_SetDirectTone(const int16_t *tone, uint32_t numSamples);

#if defined(__cplusplus)
}
#endif

#endif /* _AUDIO_DRIVER_H_ */
