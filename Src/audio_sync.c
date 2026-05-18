/* Sample-rate switching + USB/audio clock sync.
 *
 * PLLI2S table: covers the 8 rates advertised in usbd_audio.c. Numbers come
 * from RM0090 / AN3988 with HSE=8 MHz, PLLM=8 (so VCO input = 1 MHz).
 *
 * The active sync strategy is chosen by USB_SYNC_MODE in audio_config.h:
 *
 *   ASYNC:        we just publish a feedback value derived from how full
 *                 the OUT ring is relative to the target. The host adjusts
 *                 packet size. PLLI2S stays untouched.
 *
 *   ADAPTIVE:     similar idea but we re-tune PLLI2S_N once we drift far
 *                 enough that the host's packet variation can't keep up.
 *                 Causes audible glitches when re-locking; controlled rate.
 *
 *   SYNCHRONOUS:  we measure how many audio samples we've produced between
 *                 N USB SOF events. A software PI loop nudges PLLI2S_N to
 *                 hit exactly SAMPLE_RATE / 1000 samples per SOF.
 */

#include "main.h"
#include "audio_sync.h"
#include "audio_config.h"
#include "ringbuf.h"
#include "usbd_audio.h"
#include "cs43l22.h"
#include <string.h>

/* -------------------------------------------------------------------------
 * Multi-rate PLLI2S table
 * ------------------------------------------------------------------------- */
typedef struct {
    uint32_t fs_hz;
    uint16_t plli2s_n;
    uint8_t  plli2s_r;
    uint32_t i2s_audiofreq;     /* HAL constant -- maps to I2SDIV+ODD setup */
} rate_cfg_t;

const uint32_t audio_out_freqs[AUDIO_OUT_NUM_FREQS] = {
    8000, 16000, 22050, 32000, 44100, 48000, 88200, 96000
};

/* PLL values per ST BSP (stm32f4_discovery_audio.c). Tuned so PLLI2SCLK
 * divides evenly by 256*Fs, giving sub-0.1% Fs error. */
static const rate_cfg_t rate_table[] = {
    /* Fs       N    R   HAL AudioFreq const             */
    {  8000,  256,  5,  I2S_AUDIOFREQ_8K   },
    { 16000,  213,  4,  I2S_AUDIOFREQ_16K  },
    { 22050,  429,  4,  I2S_AUDIOFREQ_22K  },
    { 32000,  426,  4,  I2S_AUDIOFREQ_32K  },
    { 44100,  271,  6,  I2S_AUDIOFREQ_44K  },
    { 48000,  258,  3,  I2S_AUDIOFREQ_48K  },
    { 88200,  271,  3,  I2S_AUDIOFREQ_96K  },   /* doubled rate of 44.1k */
    { 96000,  344,  1,  I2S_AUDIOFREQ_96K  },
};

static const rate_cfg_t *find_rate(uint32_t fs)
{
    for (size_t i = 0; i < sizeof(rate_table)/sizeof(rate_table[0]); i++) {
        if (rate_table[i].fs_hz == fs) return &rate_table[i];
    }
    return NULL;
}

/* -------------------------------------------------------------------------
 * I2S3 reconfig (for speaker) + I2S2 reconfig (for mic, fixed 16 kHz)
 * ------------------------------------------------------------------------- */
static int set_i2s3_rate(uint32_t fs)
{
    const rate_cfg_t *r = find_rate(fs);
    if (!r) return -1;

    /* Stop ongoing DMA, but only if the peripheral has been brought up
     * before. Calling HAL_I2S_DMAStop on a zero-initialised handle reads
     * from address 0 and hangs in the BSY-flag wait loop. */
    if (hi2s3.State != HAL_I2S_STATE_RESET) {
        HAL_I2S_DMAStop(&hi2s3);
        HAL_I2S_DeInit(&hi2s3);
    }

    /* Reconfigure PLLI2S. */
    RCC_PeriphCLKInitTypeDef p = {0};
    p.PeriphClockSelection = RCC_PERIPHCLK_I2S;
    p.PLLI2S.PLLI2SN = r->plli2s_n;
    p.PLLI2S.PLLI2SR = r->plli2s_r;
    if (HAL_RCCEx_PeriphCLKConfig(&p) != HAL_OK) return -2;
    hi2s3.Instance         = SPI3;
    hi2s3.Init.Mode        = I2S_MODE_MASTER_TX;
    hi2s3.Init.Standard    = I2S_STANDARD_PHILIPS;
    hi2s3.Init.DataFormat  = I2S_DATAFORMAT_16B;
    hi2s3.Init.MCLKOutput  = I2S_MCLKOUTPUT_ENABLE;
    hi2s3.Init.AudioFreq   = r->i2s_audiofreq;
    hi2s3.Init.CPOL        = I2S_CPOL_LOW;
    hi2s3.Init.ClockSource = I2S_CLOCK_PLL;
    hi2s3.Init.FullDuplexMode = I2S_FULLDUPLEXMODE_DISABLE;
    if (HAL_I2S_Init(&hi2s3) != HAL_OK) return -3;
    return 0;
}

int audio_sync_init_pdm(void)
{
    /* PDM mic on I2S2 master RX, 16-bit data. We want ~1.024 MHz bit clock
     * (16 kHz PCM * 64x oversampling) from the PDM mic. With 16-bit data
     * and I2S_AUDIOFREQ_32K, the I2S frame rate is 32 kHz and bit clock =
     * 32 * 32k = 1.024 MHz. PLLI2S must already be at its target frequency
     * before calling this -- HAL_I2S_Init computes the divider from the
     * current PLLI2SCLK. */
    if (hi2s2.State != HAL_I2S_STATE_RESET) {
        HAL_I2S_DMAStop(&hi2s2);
        HAL_I2S_DeInit(&hi2s2);
    }
    hi2s2.Instance         = SPI2;
    hi2s2.Init.Mode        = I2S_MODE_MASTER_RX;
    hi2s2.Init.Standard    = I2S_STANDARD_LSB;
    hi2s2.Init.DataFormat  = I2S_DATAFORMAT_16B;
    hi2s2.Init.MCLKOutput  = I2S_MCLKOUTPUT_DISABLE;
    hi2s2.Init.AudioFreq   = I2S_AUDIOFREQ_32K;
    hi2s2.Init.CPOL        = I2S_CPOL_HIGH;
    hi2s2.Init.ClockSource = I2S_CLOCK_PLL;
    hi2s2.Init.FullDuplexMode = I2S_FULLDUPLEXMODE_DISABLE;
    if (HAL_I2S_Init(&hi2s2) != HAL_OK) return -1;
    return 0;
}

/* -------------------------------------------------------------------------
 * Public init / rate-set
 * ------------------------------------------------------------------------- */
void audio_sync_init(uint32_t sample_rate)
{
    set_i2s3_rate(sample_rate);
    audio_fb_value_q10_14 = (sample_rate / 1000U) << 14;
}

int audio_sync_set_rate(uint32_t sample_rate)
{
    int rc = set_i2s3_rate(sample_rate);
    if (rc == 0) {
        audio_fb_value_q10_14 = (sample_rate / 1000U) << 14;
        ringbuf_reset(&audio_out_ring);
    }
    return rc;
}

/* -------------------------------------------------------------------------
 * Sync-strategy specific update
 *
 * Called either from SOF (preferred -- precise 1 ms cadence) or from the
 * main loop at coarse rate. Reads OUT ring fill, decides what to do.
 * ------------------------------------------------------------------------- */
#if USB_SYNC_MODE == USB_SYNC_ASYNC
/* -------- Asynchronous: measure-and-report controller + slow integrator
 *
 * Two terms make up the published feedback rate:
 *
 *   fb_base   = device's actual DAC consumption rate, measured by
 *               snapshotting the samples_consumed counter every 64 SOFs.
 *               This is the *true* rate the device wants.
 *
 *   fb_integ  = a slow integrator that adapts to host-side packet loss.
 *               If isoc OUT packets get dropped, the ring slowly drains;
 *               the integrator compensates by asking the host to send
 *               slightly more per packet so that even after losses the
 *               net delivery matches the device's consumption.
 *
 * No proportional term -- on this loop it always overshoots and triggers
 * the same multi-second oscillation we had before. Integral alone is
 * stable and adapts to whatever loss rate the host happens to have.
 */
extern volatile uint32_t samples_consumed;

void audio_sync_update_feedback(uint32_t ring_fill, uint32_t target_fill)
{
    static uint32_t initialised  = 0;
    static uint32_t prev_samples = 0;
    static uint32_t sof_count    = 0;
    static uint32_t fb_base      = 0;
    static int32_t  fb_integ     = 0;

    if (!initialised) {
        prev_samples = samples_consumed;
        fb_base      = (audio_out_freq / 1000U) << 14;
        audio_fb_value_q10_14 = fb_base;
        initialised  = 1;
    }

    sof_count++;

    /* 1) Very slow integrator -- ticks every 32 ms.
     *
     * The controller + plant form a type-2 system (both have an
     * integrator) which oscillates without explicit damping. We use:
     *   - a much smaller integrator gain than before (err/256 vs err/64)
     *   - a tight integrator cap (~0.5 % rate adjustment, plenty for the
     *     <0.05 % loss we measured after the IRQ priority fix)
     *   - a proportional damping term below (the real fix)
     */
    if ((sof_count & 0x1F) == 0) {
        int32_t err = (int32_t)ring_fill - (int32_t)target_fill;
        fb_integ -= err / 256;
        if (fb_integ >  4096) fb_integ =  4096;
        if (fb_integ < -4096) fb_integ = -4096;
    }

    /* 2) DAC-consumption measurement -- every 64 ms. */
    if ((sof_count & 0x3F) == 0) {
        uint32_t now   = samples_consumed;
        uint32_t delta = now - prev_samples;
        prev_samples   = now;
        /* delta int16 (stereo) per 64 ms -> Q10.14 stereo-frames per ms:
         * (delta / 2) / 64 << 14 == delta * 128. */
        fb_base = delta * 128U;
    }

    /* 3) Proportional damping -- evaluated every SOF, no state.
     *
     * Adds a velocity-like term so the closed loop is critically damped
     * instead of pure harmonic. Without this term, our integrator (rate
     * of change of fb) plus the plant integrator (rate of change of ring
     * fill from fb-vs-true-rate mismatch) oscillate with a ~36 s period
     * that spans the full ring size and causes overruns + underruns. */
    int32_t err   = (int32_t)ring_fill - (int32_t)target_fill;
    int32_t prop  = -err / 32;
    if (prop >  2048) prop =  2048;
    if (prop < -2048) prop = -2048;

    audio_fb_value_q10_14 = fb_base + (uint32_t)(fb_integ + prop);
}

#elif USB_SYNC_MODE == USB_SYNC_ADAPTIVE
/* -------- Adaptive: nudge PLLI2S_N if drift accumulates -------- */
void audio_sync_update_feedback(uint32_t ring_fill, uint32_t target_fill)
{
    static int32_t accum = 0;
    static uint32_t last_retune_ms = 0;

    int32_t err = (int32_t)ring_fill - (int32_t)target_fill;
    accum += err;

    /* Only retune at most every 200 ms; PLL re-lock causes a brief gap. */
    uint32_t now = HAL_GetTick();
    if (now - last_retune_ms < 200) return;

    /* Hysteresis: only act on substantial drift. */
    if (accum < -50000 || accum > 50000) {
        const rate_cfg_t *r = find_rate(audio_out_freq);
        if (!r) { accum = 0; return; }
        /* +1 / -1 on N gives roughly 0.5% Fs change -- coarse but harmless. */
        int delta = (accum > 0) ? -1 : +1;     /* full ring -> slow down */
        uint16_t new_n = r->plli2s_n + delta;
        if (new_n >= 50 && new_n <= 432) {
            RCC_PeriphCLKInitTypeDef p = {0};
            p.PeriphClockSelection = RCC_PERIPHCLK_I2S;
            p.PLLI2S.PLLI2SN = new_n;
            p.PLLI2S.PLLI2SR = r->plli2s_r;
            HAL_I2S_DMAStop(&hi2s3);
            HAL_RCCEx_PeriphCLKConfig(&p);
            /* DMA restart left to the rate-change/main-loop logic. */
        }
        accum = 0;
        last_retune_ms = now;
    }
}

#elif USB_SYNC_MODE == USB_SYNC_SYNCHRONOUS
/* -------- Synchronous: software PLL slaving PLLI2S to USB SOF --------
 *
 * audio_on_sof() in main.c publishes a signed `synchro_sample_error`:
 * (samples consumed since last window) - (expected samples). We retune
 * PLLI2S_N by ±1 when the error drifts past a threshold. Same caveats as
 * adaptive mode -- a brief glitch each re-lock. Synchronous is the weakest
 * of the three on F407 because the chip lacks SOF-locked audio PLL
 * hardware; this is the software stand-in.
 */
extern volatile int32_t synchro_sample_error;

void audio_sync_update_feedback(uint32_t ring_fill, uint32_t target_fill)
{
    (void)ring_fill;
    (void)target_fill;
    static uint32_t last_retune_ms = 0;

    int32_t err = synchro_sample_error;     /* snapshot */
    uint32_t now = HAL_GetTick();
    if (now - last_retune_ms < 200) return;

    if (err > 4 || err < -4) {
        const rate_cfg_t *r = find_rate(audio_out_freq);
        if (!r) return;
        int delta = (err > 0) ? -1 : +1;    /* too many samples -> slow down */
        uint16_t new_n = r->plli2s_n + delta;
        if (new_n >= 50 && new_n <= 432) {
            RCC_PeriphCLKInitTypeDef p = {0};
            p.PeriphClockSelection = RCC_PERIPHCLK_I2S;
            p.PLLI2S.PLLI2SN = new_n;
            p.PLLI2S.PLLI2SR = r->plli2s_r;
            HAL_I2S_DMAStop(&hi2s3);
            HAL_RCCEx_PeriphCLKConfig(&p);
        }
        synchro_sample_error = 0;
        last_retune_ms = now;
    }
}
#endif
