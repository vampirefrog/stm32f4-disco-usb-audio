/* STM32F4-Discovery USB audio interface -- top-level glue.
 *
 * Boot order:
 *   1. HAL_Init, SystemClock_Config (168 MHz from 8 MHz HSE + 48 MHz for USB)
 *   2. GPIO (LEDs + CS43L22 reset), I2C1, I2S2 (PDM), I2S3 (DAC)
 *   3. cs43l22_init then cs43l22_play
 *   4. USBD Init + register the AUDIO class + USBD Start
 *   5. Start I2S TX with silence and I2S RX
 *   6. Main loop: drain PDM filter into the mic ring, run sync update,
 *      LED heartbeat.
 *
 * Three sync strategies share the same data path; differences live in
 * audio_sync.c and (for SOF-locked mode) in audio_on_sof() below.
 */

#include "main.h"
#include "audio_config.h"
#include "audio_sync.h"
#include "cs43l22.h"
#include "pdm_filter.h"
#include "ringbuf.h"
#include "usbd_audio.h"
#include "usbd_desc.h"
#include "usbd_core.h"
#include <string.h>

/* --- Handles ------------------------------------------------------------ */
/* hpcd_USB_OTG_FS lives in usbd_conf.c (defined by USBD_LL_Init) */
I2C_HandleTypeDef hi2c1;
I2S_HandleTypeDef hi2s2;
I2S_HandleTypeDef hi2s3;
USBD_HandleTypeDef hUsbDeviceFS;

/* --- Audio buffers ------------------------------------------------------ */
/* I2S3 TX (DAC). 256 stereo samples = 512 int16. At 48 kHz half-cb = ~2.7 ms. */
#define DAC_BUF_SAMPLES         512U
static int16_t dac_tx_buf[DAC_BUF_SAMPLES];

/* I2S2 RX (PDM). 16-bit DMA grabs 16 PDM bits per int16; 512 int16 = 8192
 * PDM bits = 8 ms at 1.024 MHz = 128 PCM samples after decimate-by-64. */
#define PDM_BUF_INT16           512U
static int16_t pdm_rx_buf[PDM_BUF_INT16];

/* Ring buffers (samples = int16). Sized in audio_config.h. */
static int16_t out_ring_storage[RING_OUT_SAMPLES];
static int16_t in_ring_storage [RING_IN_SAMPLES];

/* PDM CIC decimator state. */
static pdm_cic_t pdm_filter;

/* --- Sync-mode SOF/DMA bookkeeping ------------------------------------- */
volatile uint32_t samples_consumed = 0;   /* int16 samples sent to DAC (extern in audio_sync.c) */
static volatile uint32_t sof_counter      = 0;   /* incremented in audio_on_sof */
static volatile uint32_t pending_rate_change = 0;  /* nonzero = new Fs to apply */
static volatile int8_t   pending_mic_state   = -1; /* 0=stop, 1=start, -1=no change */

/* Mic mute state -- combined OR of host UAC mute on FU_MIC and the local
 * user-button toggle. When muted, the samples we put into the USB IN
 * endpoint are zeroed (we still capture and decimate PDM at the same rate
 * so latency / rate stays consistent). */
static volatile uint8_t  host_mic_mute = 0;
static volatile uint8_t  user_mic_mute = 0;
volatile uint8_t         mic_muted_flag = 0;     /* read by usbd_audio.c */

static void mic_mute_recompute(void)
{
    mic_muted_flag = host_mic_mute || user_mic_mute;
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_GREEN_Pin,
                      mic_muted_flag ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* --- Diagnostics (read these via gdb after audio glitches) ------------- */
volatile uint32_t in_ring_overruns     = 0;
volatile uint32_t in_ring_underruns    = 0;
volatile uint32_t in_ring_min_fill     = 0xFFFFFFFFU;
volatile uint32_t pdm_dropped_samples  = 0;
volatile int32_t  pdm_peak_abs         = 0;
volatile uint32_t out_ring_underruns   = 0;
volatile uint32_t out_ring_overruns    = 0;
volatile uint32_t out_ring_min_fill    = 0xFFFFFFFFU;
volatile uint32_t out_ring_max_fill    = 0;
volatile uint32_t out_dropped_samples  = 0;
volatile uint32_t usb_out_packets      = 0;
volatile uint32_t usb_out_incomplete   = 0;
volatile uint32_t usb_out_samples_total = 0; /* int16 samples received total -> measure host rate */
volatile uint32_t usb_out_min_stereo   = 0xFFFFFFFFU; /* min stereo-frames per packet seen */
volatile uint32_t usb_out_max_stereo   = 0;          /* max stereo-frames per packet seen */
#if USB_SYNC_MODE == USB_SYNC_SYNCHRONOUS
static volatile uint32_t synchro_last_consumed = 0;
volatile int32_t synchro_sample_error = 0;   /* read by audio_sync.c */
#endif

/* --- Static prototypes -------------------------------------------------- */
static void SystemClock_Config(void);
static void gpio_init(void);
static void i2c1_init(void);

/* ----------------------------------------------------------------------- */
int main(void)
{
    HAL_Init();
    SystemClock_Config();

    gpio_init();
    i2c1_init();
    /* Order matters: audio_sync_init configures PLLI2S, which feeds both
     * I2S3 (speaker) and I2S2 (PDM mic). I2S2's divider is computed at
     * HAL_I2S_Init time from the current PLLI2SCLK, so PLLI2S must be at
     * its final frequency BEFORE we init I2S2. */
    audio_sync_init(AUDIO_OUT_FREQ_DEFAULT); /* PLLI2S + I2S3 at 48 kHz */
    audio_sync_init_pdm();              /* I2S2 RX init -- needs PLLI2S */
    cs43l22_init(80);
    cs43l22_play();

    /* Ring buffers + PDM filter. */
    ringbuf_init(&audio_out_ring, out_ring_storage, RING_OUT_SAMPLES);
    ringbuf_init(&audio_in_ring,  in_ring_storage,  RING_IN_SAMPLES);
    pdm_cic_init(&pdm_filter, PDM_DECIMATION);

    /* Pre-fill OUT ring with silence so DAC doesn't underrun at startup. */
    int16_t zeros[256] = {0};
    for (uint32_t i = 0; i < RING_OUT_TARGET; i += 256) {
        ringbuf_write(&audio_out_ring, zeros, 256);
    }

    /* USB init. */
    USBD_Init(&hUsbDeviceFS, &AUDIO_Desc, 0);
    USBD_RegisterClass(&hUsbDeviceFS, &USBD_AUDIO);
    USBD_Start(&hUsbDeviceFS);

    /* Start DAC TX. The PDM mic capture is started on demand, when the host
     * selects alt 1 on the mic AS interface -- see audio_on_mic_alt_change. */
    memset(dac_tx_buf, 0, sizeof(dac_tx_buf));
    HAL_I2S_Transmit_DMA(&hi2s3, (uint16_t *)dac_tx_buf, DAC_BUF_SAMPLES);

    /* LEDs:
     *   red    = continuous "ok" indicator (Error_Handler blinks all four)
     *   green  = mic muted (host UAC mute on FU_MIC OR USER button pressed)
     *   blue   = host is streaming to the speaker (alt 1 on AS spk IF)
     *   orange = host is recording from the mic    (alt 1 on AS mic IF)  */
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_RED_Pin, GPIO_PIN_SET);

    /* Button polling state. Press = PA0 high (board has external 100k
     * pull-down; switch ties to +3V3 when pressed). Toggle user_mute on
     * the rising edge after the input has been stable for 3 samples. */
    uint32_t last_button_poll = 0;
    uint8_t  btn_state    = 0;     /* current debounced state */
    uint8_t  btn_stable_n = 0;     /* samples we've seen agreeing */
    uint8_t  btn_last_raw = 0;

    while (1) {
        /* Feedback controller is ticked from audio_on_sof() at the natural
         * 1 kHz SOF cadence -- not from this loop. */

        /* Apply any pending rate change from the USB ISR. Must happen in
         * thread context because reinitialising PLLI2S / I2S calls
         * HAL_Delay which spins on SysTick. */
        uint32_t new_fs = pending_rate_change;
        if (new_fs) {
            pending_rate_change = 0;
            HAL_I2S_DMAStop(&hi2s3);
            audio_sync_set_rate(new_fs);
            memset(dac_tx_buf, 0, sizeof(dac_tx_buf));
            HAL_I2S_Transmit_DMA(&hi2s3, (uint16_t *)dac_tx_buf, DAC_BUF_SAMPLES);
        }

        /* Start/stop PDM capture based on host's mic alt setting. */
        int8_t mic_state = pending_mic_state;
        if (mic_state >= 0) {
            pending_mic_state = -1;
            if (mic_state == 1) {
                pdm_cic_init(&pdm_filter, PDM_DECIMATION);
                ringbuf_reset(&audio_in_ring);
                HAL_I2S_Receive_DMA(&hi2s2, (uint16_t *)pdm_rx_buf, PDM_BUF_INT16);
            } else {
                HAL_I2S_DMAStop(&hi2s2);
            }
        }

        /* Button: poll every 10 ms, accept new state after 3 consistent
         * samples (~30 ms total -- well above any contact bounce). */
        if (HAL_GetTick() - last_button_poll >= 10) {
            last_button_poll = HAL_GetTick();
            uint8_t raw = HAL_GPIO_ReadPin(USER_BUTTON_Port, USER_BUTTON_Pin)
                          == GPIO_PIN_SET;
            if (raw == btn_last_raw) {
                if (btn_stable_n < 3) btn_stable_n++;
                if (btn_stable_n == 3 && raw != btn_state) {
                    btn_state = raw;
                    if (btn_state) {              /* rising edge -> press   */
                        user_mic_mute = !user_mic_mute;
                        mic_mute_recompute();
                    }
                }
            } else {
                btn_last_raw = raw;
                btn_stable_n = 0;
            }
        }
    }
}

/* -------------------------------------------------------------------------
 * I2S DMA callbacks
 *
 * DAC TX: half/full callbacks fire when DMA reaches mid / end of the
 * circular dac_tx_buf. Pull the corresponding half from audio_out_ring.
 *
 * PDM RX: same idea but the data we read is raw PDM (1 bit / DMA bit).
 * Feed the CIC filter and push PCM into audio_in_ring.
 * ------------------------------------------------------------------------- */
static inline void fill_dac_half(uint16_t offset, uint16_t count)
{
    uint32_t fill_before = ringbuf_fill(&audio_out_ring);
    if (fill_before < out_ring_min_fill) out_ring_min_fill = fill_before;
    if (fill_before > out_ring_max_fill) out_ring_max_fill = fill_before;
    if (fill_before < count) out_ring_underruns++;
    ringbuf_read_padded(&audio_out_ring, &dac_tx_buf[offset], count);
    samples_consumed += count;
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance != SPI3) return;
    fill_dac_half(0, DAC_BUF_SAMPLES / 2U);
}

void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance != SPI3) return;
    fill_dac_half(DAC_BUF_SAMPLES / 2U, DAC_BUF_SAMPLES / 2U);
}

static inline void process_pdm_half(uint16_t offset, uint16_t count)
{
    int16_t pcm[64];
    uint32_t n = pdm_cic_process(&pdm_filter, &pdm_rx_buf[offset], count, pcm);
    if (n) {
        for (uint32_t i = 0; i < n; i++) {
            int32_t v = pcm[i] < 0 ? -pcm[i] : pcm[i];
            if (v > pdm_peak_abs) pdm_peak_abs = v;
        }
        uint32_t wrote = ringbuf_write(&audio_in_ring, pcm, n);
        if (wrote < n) {
            in_ring_overruns++;
            pdm_dropped_samples += (n - wrote);
        }
    }
}

void HAL_I2S_RxHalfCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance != SPI2) return;
    process_pdm_half(0, PDM_BUF_INT16 / 2U);
}

void HAL_I2S_RxCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance != SPI2) return;
    process_pdm_half(PDM_BUF_INT16 / 2U, PDM_BUF_INT16 / 2U);
}

/* -------------------------------------------------------------------------
 * Hooks from usbd_audio.c
 * ------------------------------------------------------------------------- */
void audio_on_sof(void)
{
    sof_counter++;

#if USB_SYNC_MODE == USB_SYNC_ASYNC
    audio_sync_update_feedback(ringbuf_fill(&audio_out_ring), RING_OUT_TARGET);
#endif

#if USB_SYNC_MODE == USB_SYNC_SYNCHRONOUS
    /* Every 64 SOFs (~64 ms), publish the consumed-vs-expected error.
     * audio_sync_update_feedback() (called from main loop) reads it and
     * decides whether to retune PLLI2S_N. */
    if ((sof_counter & 0x3F) == 0) {
        uint32_t expected = (audio_out_freq / 1000U) * 64U * AUDIO_OUT_CHANNELS;
        uint32_t actual   = samples_consumed - synchro_last_consumed;
        synchro_last_consumed = samples_consumed;
        synchro_sample_error  = (int32_t)actual - (int32_t)expected;
    }
#endif
}

void audio_on_speaker_alt_change(uint8_t alt)
{
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_BLUE_Pin,
                      alt ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void audio_on_spk_mute_change(uint8_t mute)
{
    /* Stored for completeness; the host already silences its own output
     * stream when muting, and we don't drive a LED off this. */
    (void)mute;
}

void audio_on_mic_mute_change(uint8_t mute)
{
    host_mic_mute = mute;
    mic_mute_recompute();
}

void audio_on_mic_alt_change(uint8_t alt)
{
    /* Called from USB ISR -- defer the actual DMA stop/start to the main
     * loop. We don't want to spend CPU on PDM capture when no host app is
     * recording (avoids ring overruns + ~5%% CPU savings + less IRQ
     * load that could interfere with USB scheduling). */
    pending_mic_state = (alt == 1) ? 1 : 0;
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_ORANGE_Pin, alt ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void audio_on_rate_changed(uint32_t new_freq)
{
    /* Called from USB ISR context -- defer the heavy reconfig to the main
     * loop, which can safely call HAL_Delay. */
    pending_rate_change = new_freq;
}

/* -------------------------------------------------------------------------
 * Clock tree: 168 MHz SYSCLK, 48 MHz for USB OTG_FS, PLLI2S set up later
 * by audio_sync_init().
 * ------------------------------------------------------------------------- */
static void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState       = RCC_HSE_ON;
    osc.PLL.PLLState   = RCC_PLL_ON;
    osc.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM       = 8;     /* 8 MHz / 8 = 1 MHz to VCO            */
    osc.PLL.PLLN       = 336;   /* VCO = 336 MHz                       */
    osc.PLL.PLLP       = RCC_PLLP_DIV2;   /* SYSCLK = 168 MHz          */
    osc.PLL.PLLQ       = 7;     /* USB = 336/7 = 48 MHz                */
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                       | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;     /* AHB = 168 MHz          */
    clk.APB1CLKDivider = RCC_HCLK_DIV4;       /* APB1 = 42 MHz max      */
    clk.APB2CLKDivider = RCC_HCLK_DIV2;       /* APB2 = 84 MHz max      */
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5) != HAL_OK) Error_Handler();
}

/* -------------------------------------------------------------------------
 * Peripheral init
 * ------------------------------------------------------------------------- */
static void gpio_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    GPIO_InitTypeDef gp = {0};

    /* LEDs */
    gp.Pin   = LED_GREEN_Pin | LED_ORANGE_Pin | LED_RED_Pin | LED_BLUE_Pin;
    gp.Mode  = GPIO_MODE_OUTPUT_PP;
    gp.Pull  = GPIO_NOPULL;
    gp.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED_GPIO_Port, &gp);
    HAL_GPIO_WritePin(LED_GPIO_Port,
        LED_GREEN_Pin | LED_ORANGE_Pin | LED_RED_Pin | LED_BLUE_Pin,
        GPIO_PIN_RESET);

    /* CS43L22 reset (active low) -- start low so DAC stays in reset
     * until cs43l22_init drives it high. */
    gp.Pin   = CS43L22_RESET_Pin;
    HAL_GPIO_Init(CS43L22_RESET_Port, &gp);
    HAL_GPIO_WritePin(CS43L22_RESET_Port, CS43L22_RESET_Pin, GPIO_PIN_RESET);

    /* USER button -- input, no pull (board has external 100k pull-down). */
    GPIO_InitTypeDef bp = {0};
    bp.Pin   = USER_BUTTON_Pin;
    bp.Mode  = GPIO_MODE_INPUT;
    bp.Pull  = GPIO_NOPULL;
    bp.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(USER_BUTTON_Port, &bp);
}

static void i2c1_init(void)
{
    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000;
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1     = 0x33;
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2     = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) Error_Handler();
}

void Error_Handler(void)
{
    /* Blink all four LEDs together. Interrupts disabled so SysTick won't
     * tick -- use a counted busy loop for the delay (~250 ms at 168 MHz
     * with -O2 the compiler keeps the volatile-counter loop). */
    __disable_irq();
    const uint16_t all = LED_GREEN_Pin | LED_ORANGE_Pin
                       | LED_RED_Pin   | LED_BLUE_Pin;
    while (1) {
        HAL_GPIO_WritePin(LED_GPIO_Port, all, GPIO_PIN_SET);
        for (volatile uint32_t i = 0; i < 8000000U; i++) { }
        HAL_GPIO_WritePin(LED_GPIO_Port, all, GPIO_PIN_RESET);
        for (volatile uint32_t i = 0; i < 8000000U; i++) { }
    }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line) { (void)file; (void)line; }
#endif
