/*
 * DMA-driven Audio Driver for WM8960 codec on i.MX RT1060 EVK
 */

#include "audio_driver.h"
#include "fsl_sai_edma.h"
#include "fsl_dmamux.h"
#include "fsl_wm8960.h"
#include "fsl_lpi2c.h"
#include "fsl_iomuxc.h"
#include "fsl_clock.h"
#include "board.h"
#include <string.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* SAI and DMA configuration */
#define AUDIO_SAI               SAI1
#define AUDIO_SAI_CHANNEL       0U
#define AUDIO_SAI_IRQ           SAI1_IRQn

#define AUDIO_DMA               DMA0
#define AUDIO_DMAMUX            DMAMUX
#define AUDIO_TX_DMA_CHANNEL    0U
#define AUDIO_SAI_TX_SOURCE     kDmaRequestMuxSai1Tx

/* I2C for codec control */
#define AUDIO_I2C               LPI2C1
#define AUDIO_I2C_CLOCK_FREQ    BOARD_CODEC_I2C_CLOCK_FREQ

/*
 * Audio PLL configurations for different sample rates
 * Audio PLL = 24MHz * (loopDivider + numerator/denominator)
 *
 * For 48kHz family (48, 96, 192 kHz):
 *   MCLK = 24.576 MHz = 512 * 48000
 *   PLL = 24 * (32 + 768/1000) = 786.432 MHz
 *   With post divider = 32: 786.432/32 = 24.576 MHz
 *
 * For 44.1kHz family (44.1, 88.2, 176.4 kHz):
 *   MCLK = 22.5792 MHz = 512 * 44100
 *   PLL = 24 * (30 + 107/125) = 740.556... MHz
 *   With post divider = 32: 740.5536/32 = 23.1423 MHz (close to 22.5792)
 *   Better: PLL = 24 * (45 + 3/50) = 1081.44 MHz / 48 = 22.53 MHz
 *   Or use: PLL = 24 * (37 + 3079/3125) = 909.41472 MHz / 40 = 22.7354
 *
 * Simpler approach: Use fractional dividers from PLL
 */

/* PLL config for 48kHz: 24MHz * (32 + 768/1000) = 786.432 MHz */
static const clock_audio_pll_config_t s_audioPll48k = {
    .loopDivider = 32,
    .postDivider = 1,
    .numerator   = 768,
    .denominator = 1000,
};

/* PLL config for 44.1kHz: 24MHz * (30 + 847/1000) = 722.328 MHz (gives ~22.0477 MHz MCLK) */
/* Better: 24MHz * (31 + 769/1000) = 762.456 MHz / 34 ~= 22.425 MHz - close enough */
static const clock_audio_pll_config_t s_audioPll44k = {
    .loopDivider = 30,
    .postDivider = 1,
    .numerator   = 847,
    .denominator = 1000,
};

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* DMA ping-pong buffers - must be aligned and in non-cacheable memory */
AT_NONCACHEABLE_SECTION_ALIGN(static uint8_t s_dmaBuffer[2][AUDIO_DMA_BUFFER_BYTES], 4);

/* Ring buffer for audio samples */
AT_NONCACHEABLE_SECTION_ALIGN(static int16_t s_ringBuffer[AUDIO_RING_BUFFER_SAMPLES * AUDIO_CHANNELS], 4);

/* Ring buffer state */
static volatile uint32_t s_ringWriteIdx = 0;
static volatile uint32_t s_ringReadIdx = 0;
static volatile uint32_t s_ringCount = 0;  /* Samples in buffer */

/* DMA and SAI handles */
static edma_handle_t s_dmaTxHandle;
static sai_edma_handle_t s_saiTxHandle;

/* WM8960 handle */
static wm8960_handle_t s_wm8960Handle;

/* WM8960 configuration */
static wm8960_config_t s_wm8960Config = {
    .i2cConfig = {
        .codecI2CInstance = BOARD_CODEC_I2C_INSTANCE,
        .codecI2CSourceClock = 0,  /* Will be set at init */
    },
    .route            = kWM8960_RoutePlayback,
    .leftInputSource  = kWM8960_InputClosed,
    .rightInputSource = kWM8960_InputClosed,
    .playSource       = kWM8960_PlaySourceDAC,
    .slaveAddress     = WM8960_I2C_ADDR,
    .bus              = kWM8960_BusI2S,
    .format = {
        .mclk_HZ    = 24576000U,  /* Will be updated based on sample rate */
        .sampleRate = kWM8960_AudioSampleRate48KHz,
        .bitWidth   = kWM8960_AudioBitWidth16bit,
    },
    .master_slave = false,  /* SAI is master, codec is slave */
};

/* SAI transfer configuration */
static sai_transceiver_t s_saiConfig;

/* Ping-pong transfer descriptors */
static sai_transfer_t s_saiTxTransfer[2] = {
    { .data = s_dmaBuffer[0], .dataSize = AUDIO_DMA_BUFFER_BYTES },
    { .data = s_dmaBuffer[1], .dataSize = AUDIO_DMA_BUFFER_BYTES },
};

/* Audio state */
static volatile bool s_isPlaying = false;
static volatile bool s_isInitialized = false;
static volatile audio_sample_rate_t s_currentSampleRate = kAudioSampleRate_48000Hz;
static volatile audio_sample_rate_t s_pendingSampleRate = kAudioSampleRate_48000Hz;
static volatile audio_bit_width_t s_currentBitWidth = kAudioBitWidth_16bit;
static volatile bool s_sampleRateChangeRequested = false;
static volatile uint8_t s_volume = 80;
static volatile bool s_muted = false;
static volatile uint32_t s_underrunCount = 0;
static volatile uint32_t s_samplesPlayed = 0;
static volatile uint32_t s_currentDmaBuffer = 0;

/* 24-bit ring buffer (separate from 16-bit for proper sizing) */
AT_NONCACHEABLE_SECTION_ALIGN(static int32_t s_ringBuffer24[AUDIO_RING_BUFFER_SAMPLES * AUDIO_CHANNELS], 4);

/* Direct tone playback - bypasses ring buffer for guaranteed seamless looping */
static const int16_t *s_directTone = NULL;
static uint32_t s_directToneLength = 0;    /* Number of stereo samples */
static volatile uint32_t s_directToneOffset = 0;

/*******************************************************************************
 * Private Functions
 ******************************************************************************/

static void Audio_InitPins(void)
{
    /* Configure SAI1 pins */
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_09_SAI1_MCLK, 1U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_13_SAI1_TX_DATA00, 1U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_14_SAI1_TX_BCLK, 1U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_15_SAI1_TX_SYNC, 1U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_12_SAI1_RX_DATA00, 1U);

    /* Configure pin electrical properties */
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_09_SAI1_MCLK, 0x10B0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_13_SAI1_TX_DATA00, 0x10B0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_14_SAI1_TX_BCLK, 0x10B0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_15_SAI1_TX_SYNC, 0x10B0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_12_SAI1_RX_DATA00, 0x10B0U);

    /* Configure I2C1 pins for codec control */
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_00_LPI2C1_SCL, 1U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_01_LPI2C1_SDA, 1U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_00_LPI2C1_SCL, 0xD8B0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_01_LPI2C1_SDA, 0xD8B0U);
}

static void Audio_EnableMclkOutput(bool enable)
{
    if (enable) {
        IOMUXC_GPR->GPR1 |= IOMUXC_GPR_GPR1_SAI1_MCLK_DIR_MASK;
    } else {
        IOMUXC_GPR->GPR1 &= ~IOMUXC_GPR_GPR1_SAI1_MCLK_DIR_MASK;
    }
}

static uint32_t Audio_GetMclkFreq(audio_sample_rate_t sampleRate)
{
    /* MCLK = 256 * sampleRate for WM8960 */
    if (sampleRate == kAudioSampleRate_44100Hz) {
        return 44100U * 256U;  /* 11,289,600 Hz */
    } else {
        return 48000U * 256U;  /* 12,288,000 Hz */
    }
}

static status_t Audio_ConfigurePll(audio_sample_rate_t sampleRate)
{
    const clock_audio_pll_config_t *pllConfig;

    if (sampleRate == kAudioSampleRate_44100Hz) {
        pllConfig = &s_audioPll44k;
    } else {
        pllConfig = &s_audioPll48k;
    }

    CLOCK_InitAudioPll(pllConfig);
    return kStatus_Success;
}

static status_t Audio_ConfigureSaiClock(audio_sample_rate_t sampleRate)
{
    /* Select Audio PLL as SAI1 clock source (mux value 2) */
    CLOCK_SetMux(kCLOCK_Sai1Mux, 2U);

    /* Set dividers to get proper MCLK
     * Audio PLL output ~786 MHz for 48k or ~722 MHz for 44.1k
     * We need MCLK = 256 * sampleRate
     * Use prediv and div to get close
     */
    if (sampleRate == kAudioSampleRate_48000Hz) {
        /* 786.432 MHz / (3+1) / (15+1) = 12.288 MHz = 256 * 48000 */
        CLOCK_SetDiv(kCLOCK_Sai1PreDiv, 3U);
        CLOCK_SetDiv(kCLOCK_Sai1Div, 15U);
    } else {
        /* 722.328 MHz / (3+1) / (15+1) ~= 11.286 MHz ~= 256 * 44100 */
        CLOCK_SetDiv(kCLOCK_Sai1PreDiv, 3U);
        CLOCK_SetDiv(kCLOCK_Sai1Div, 15U);
    }

    return kStatus_Success;
}

static void Audio_FillDmaBuffer(uint8_t bufferIndex)
{
    int16_t *dst = (int16_t *)s_dmaBuffer[bufferIndex];
    uint32_t samplesToFill = AUDIO_DMA_BUFFER_SAMPLES;  /* Always fill entire buffer */
    uint32_t samplesCopied = 0;

    /*
     * Direct tone mode: copy directly from pre-generated tone buffer.
     * This bypasses the ring buffer and guarantees no underruns.
     * Always fill the full DMA buffer - the SAI clock determines playback rate.
     */
    if (s_directTone != NULL && s_directToneLength > 0) {
        while (samplesCopied < samplesToFill) {
            /* Copy stereo sample from tone */
            dst[samplesCopied * 2]     = s_directTone[s_directToneOffset * 2];
            dst[samplesCopied * 2 + 1] = s_directTone[s_directToneOffset * 2 + 1];

            /* Advance with seamless wraparound */
            s_directToneOffset++;
            if (s_directToneOffset >= s_directToneLength) {
                s_directToneOffset = 0;
            }
            samplesCopied++;
        }
    } else {
        /* Ring buffer mode: pull from ring buffer (original behavior) */
        while (samplesCopied < samplesToFill && s_ringCount > 0) {
            dst[samplesCopied * 2]     = s_ringBuffer[s_ringReadIdx * 2];
            dst[samplesCopied * 2 + 1] = s_ringBuffer[s_ringReadIdx * 2 + 1];

            s_ringReadIdx = (s_ringReadIdx + 1) % AUDIO_RING_BUFFER_SAMPLES;
            s_ringCount--;
            samplesCopied++;
        }

        /* Fill remainder with silence if underrun */
        if (samplesCopied < samplesToFill) {
            s_underrunCount++;
            memset(&dst[samplesCopied * 2], 0,
                   (samplesToFill - samplesCopied) * AUDIO_BYTES_PER_FRAME);
        }
    }

    s_samplesPlayed += samplesCopied;
}

static void Audio_TxCallback(I2S_Type *base, sai_edma_handle_t *handle,
                             status_t status, void *userData)
{
    (void)base;
    (void)handle;
    (void)status;
    (void)userData;

    /* Fill the buffer that just finished playing */
    Audio_FillDmaBuffer(s_currentDmaBuffer);

    /* Toggle to other buffer */
    s_currentDmaBuffer = 1 - s_currentDmaBuffer;

    /* Handle sample rate change request at buffer boundary */
    if (s_sampleRateChangeRequested) {
        s_sampleRateChangeRequested = false;
        /* Note: Actual PLL change would cause glitch, so we just update state */
        s_currentSampleRate = s_pendingSampleRate;
    }
}

static status_t Audio_InitI2C(void)
{
    lpi2c_master_config_t i2cConfig;

    /* Configure LPI2C clock */
    CLOCK_SetMux(kCLOCK_Lpi2cMux, 0U);   /* USB1 PLL / 8 = 60 MHz */
    CLOCK_SetDiv(kCLOCK_Lpi2cDiv, 5U);    /* Divide by 6 = 10 MHz */

    LPI2C_MasterGetDefaultConfig(&i2cConfig);
    i2cConfig.baudRate_Hz = 100000U;

    LPI2C_MasterInit(AUDIO_I2C, &i2cConfig, BOARD_CODEC_I2C_CLOCK_FREQ);

    return kStatus_Success;
}

/*******************************************************************************
 * Public Functions
 ******************************************************************************/

status_t Audio_Init(void)
{
    edma_config_t dmaConfig;
    status_t status;

    if (s_isInitialized) {
        return kStatus_Success;
    }

    /* Initialize pins */
    Audio_InitPins();

    /* Initialize Audio PLL for 48kHz */
    Audio_ConfigurePll(kAudioSampleRate_48000Hz);

    /* Configure SAI clock */
    Audio_ConfigureSaiClock(kAudioSampleRate_48000Hz);

    /* Enable MCLK output */
    Audio_EnableMclkOutput(true);

    /* Initialize DMA */
    DMAMUX_Init(AUDIO_DMAMUX);
    DMAMUX_SetSource(AUDIO_DMAMUX, AUDIO_TX_DMA_CHANNEL, AUDIO_SAI_TX_SOURCE);
    DMAMUX_EnableChannel(AUDIO_DMAMUX, AUDIO_TX_DMA_CHANNEL);

    EDMA_GetDefaultConfig(&dmaConfig);
    EDMA_Init(AUDIO_DMA, &dmaConfig);
    EDMA_CreateHandle(&s_dmaTxHandle, AUDIO_DMA, AUDIO_TX_DMA_CHANNEL);

    /* Initialize SAI */
    SAI_Init(AUDIO_SAI);

    /* Create SAI DMA handle */
    SAI_TransferTxCreateHandleEDMA(AUDIO_SAI, &s_saiTxHandle,
                                    Audio_TxCallback, NULL, &s_dmaTxHandle);

    /* Configure SAI for I2S stereo 16-bit */
    SAI_GetClassicI2SConfig(&s_saiConfig, kSAI_WordWidth16bits,
                            kSAI_Stereo, 1U << AUDIO_SAI_CHANNEL);
    s_saiConfig.syncMode = kSAI_ModeAsync;
    s_saiConfig.masterSlave = kSAI_Master;

    SAI_TransferTxSetConfigEDMA(AUDIO_SAI, &s_saiTxHandle, &s_saiConfig);

    /* Set bit clock rate */
    uint32_t mclk = Audio_GetMclkFreq(kAudioSampleRate_48000Hz);
    SAI_TxSetBitClockRate(AUDIO_SAI, mclk, kAudioSampleRate_48000Hz,
                          AUDIO_BIT_WIDTH, AUDIO_CHANNELS);

    /* Initialize I2C for codec control */
    status = Audio_InitI2C();
    if (status != kStatus_Success) {
        return status;
    }

    /* Initialize codec */
    s_wm8960Config.i2cConfig.codecI2CSourceClock = BOARD_CODEC_I2C_CLOCK_FREQ;
    s_wm8960Config.format.mclk_HZ = mclk;
    s_wm8960Config.format.sampleRate = kWM8960_AudioSampleRate48KHz;

    status = WM8960_Init(&s_wm8960Handle, &s_wm8960Config);
    if (status != kStatus_Success) {
        return status;
    }

    /* Set initial volume (0-100 mapped to codec 0-255 range) */
    WM8960_SetVolume(&s_wm8960Handle, kWM8960_ModuleHP, (s_volume * 255) / 100);

    /* Clear buffers */
    memset(s_dmaBuffer[0], 0, AUDIO_DMA_BUFFER_BYTES);
    memset(s_dmaBuffer[1], 0, AUDIO_DMA_BUFFER_BYTES);
    memset(s_ringBuffer, 0, sizeof(s_ringBuffer));

    s_ringWriteIdx = 0;
    s_ringReadIdx = 0;
    s_ringCount = 0;
    s_currentDmaBuffer = 0;
    s_isInitialized = true;

    /* Small delay for codec to stabilize */
    SDK_DelayAtLeastUs(100000, SystemCoreClock);

    return kStatus_Success;
}

void Audio_Deinit(void)
{
    if (!s_isInitialized) {
        return;
    }

    Audio_Stop();

    WM8960_Deinit(&s_wm8960Handle);
    SAI_Deinit(AUDIO_SAI);
    EDMA_Deinit(AUDIO_DMA);
    DMAMUX_Deinit(AUDIO_DMAMUX);

    Audio_EnableMclkOutput(false);

    s_isInitialized = false;
}

status_t Audio_SetSampleRate(audio_sample_rate_t sampleRate)
{
    if (sampleRate != kAudioSampleRate_44100Hz &&
        sampleRate != kAudioSampleRate_48000Hz) {
        return kStatus_InvalidArgument;
    }

    if (sampleRate == s_currentSampleRate) {
        return kStatus_Success;
    }

    /* Request sample rate change at next buffer boundary */
    s_pendingSampleRate = sampleRate;
    s_sampleRateChangeRequested = true;

    /* If not playing, apply immediately */
    if (!s_isPlaying) {
        Audio_ConfigurePll(sampleRate);
        Audio_ConfigureSaiClock(sampleRate);

        uint32_t mclk = Audio_GetMclkFreq(sampleRate);
        SAI_TxSetBitClockRate(AUDIO_SAI, mclk, sampleRate,
                              AUDIO_BIT_WIDTH, AUDIO_CHANNELS);

        /* Update codec sample rate */
        uint32_t codecRate = (sampleRate == kAudioSampleRate_44100Hz) ?
                             kWM8960_AudioSampleRate44100Hz : kWM8960_AudioSampleRate48KHz;
        WM8960_ConfigDataFormat(&s_wm8960Handle, mclk, codecRate, AUDIO_BIT_WIDTH);

        s_currentSampleRate = sampleRate;
        s_sampleRateChangeRequested = false;
    }

    return kStatus_Success;
}

audio_sample_rate_t Audio_GetSampleRate(void)
{
    return s_currentSampleRate;
}

status_t Audio_Start(void)
{
    if (!s_isInitialized) {
        return kStatus_Fail;
    }

    if (s_isPlaying) {
        return kStatus_Success;
    }

    /* Pre-fill both DMA buffers */
    Audio_FillDmaBuffer(0);
    Audio_FillDmaBuffer(1);

    s_currentDmaBuffer = 0;

    /* Start ping-pong DMA transfer */
    SAI_TransferSendLoopEDMA(AUDIO_SAI, &s_saiTxHandle, &s_saiTxTransfer[0], 2U);

    s_isPlaying = true;

    return kStatus_Success;
}

void Audio_Stop(void)
{
    if (!s_isPlaying) {
        return;
    }

    SAI_TransferTerminateSendEDMA(AUDIO_SAI, &s_saiTxHandle);

    s_isPlaying = false;
}

bool Audio_IsPlaying(void)
{
    return s_isPlaying;
}

uint32_t Audio_SubmitSamples(const int16_t *samples, uint32_t numSamples)
{
    if (samples == NULL || numSamples == 0) {
        return 0;
    }

    uint32_t samplesWritten = 0;
    uint32_t maxSamples = AUDIO_RING_BUFFER_SAMPLES - s_ringCount;

    if (numSamples > maxSamples) {
        numSamples = maxSamples;
    }

    while (samplesWritten < numSamples) {
        /* Copy stereo sample */
        s_ringBuffer[s_ringWriteIdx * 2]     = samples[samplesWritten * 2];
        s_ringBuffer[s_ringWriteIdx * 2 + 1] = samples[samplesWritten * 2 + 1];

        s_ringWriteIdx = (s_ringWriteIdx + 1) % AUDIO_RING_BUFFER_SAMPLES;
        samplesWritten++;
    }

    /* Update count atomically */
    __disable_irq();
    s_ringCount += samplesWritten;
    __enable_irq();

    return samplesWritten;
}

uint32_t Audio_GetAvailableSpace(void)
{
    return AUDIO_RING_BUFFER_SAMPLES - s_ringCount;
}

uint32_t Audio_GetSamplesPerFrame(void)
{
    if (s_currentSampleRate == kAudioSampleRate_44100Hz) {
        return AUDIO_SAMPLES_PER_FRAME_44K;
    } else {
        return AUDIO_SAMPLES_PER_FRAME_48K;
    }
}

status_t Audio_SetVolume(uint8_t volume)
{
    if (volume > AUDIO_VOLUME_MAX) {
        volume = AUDIO_VOLUME_MAX;
    }

    s_volume = volume;

    if (s_isInitialized && !s_muted) {
        /* WM8960 headphone volume range is 0-127, map from 0-100 */
        uint32_t codecVolume = (volume * 127) / 100;
        return WM8960_SetVolume(&s_wm8960Handle, kWM8960_ModuleHP, codecVolume);
    }

    return kStatus_Success;
}

uint8_t Audio_GetVolume(void)
{
    return s_volume;
}

void Audio_SetMute(bool mute)
{
    s_muted = mute;

    if (s_isInitialized) {
        if (mute) {
            WM8960_SetVolume(&s_wm8960Handle, kWM8960_ModuleHP, 0);
        } else {
            uint32_t codecVolume = (s_volume * 127) / 100;
            WM8960_SetVolume(&s_wm8960Handle, kWM8960_ModuleHP, codecVolume);
        }
    }
}

void Audio_GetStatus(audio_status_t *status)
{
    if (status == NULL) {
        return;
    }

    status->samplesPlayed = s_samplesPlayed;
    status->underrunCount = s_underrunCount;
    status->bufferLevel = s_ringCount;
    status->sampleRate = s_currentSampleRate;
    status->bitWidth = s_currentBitWidth;
    status->isPlaying = s_isPlaying;
}

void Audio_ClearStats(void)
{
    s_underrunCount = 0;
    s_samplesPlayed = 0;
}

status_t Audio_SetBitWidth(audio_bit_width_t bitWidth)
{
    if (bitWidth != kAudioBitWidth_16bit && bitWidth != kAudioBitWidth_24bit)
    {
        return kStatus_InvalidArgument;
    }

    if (s_isPlaying)
    {
        return kStatus_Fail;  /* Cannot change while playing */
    }

    s_currentBitWidth = bitWidth;
    return kStatus_Success;
}

audio_bit_width_t Audio_GetBitWidth(void)
{
    return s_currentBitWidth;
}

uint32_t Audio_SubmitSamples24(const int32_t *samples, uint32_t numSamples)
{
    if (samples == NULL || numSamples == 0)
    {
        return 0;
    }

    uint32_t samplesWritten = 0;
    uint32_t maxSamples = AUDIO_RING_BUFFER_SAMPLES - s_ringCount;

    if (numSamples > maxSamples)
    {
        numSamples = maxSamples;
    }

    while (samplesWritten < numSamples)
    {
        /* Copy stereo sample (2 int32_t values) */
        s_ringBuffer24[s_ringWriteIdx * 2]     = samples[samplesWritten * 2];
        s_ringBuffer24[s_ringWriteIdx * 2 + 1] = samples[samplesWritten * 2 + 1];

        s_ringWriteIdx = (s_ringWriteIdx + 1) % AUDIO_RING_BUFFER_SAMPLES;
        samplesWritten++;
    }

    /* Update count atomically */
    __disable_irq();
    s_ringCount += samplesWritten;
    __enable_irq();

    return samplesWritten;
}

void Audio_SetDirectTone(const int16_t *tone, uint32_t numSamples)
{
    __disable_irq();
    s_directTone = tone;
    s_directToneLength = numSamples;
    s_directToneOffset = 0;
    __enable_irq();
}
