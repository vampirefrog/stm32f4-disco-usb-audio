/* Standalone DAC test: synthesize a 440 Hz sine and play it forever.
 *
 * No USB, no PDM mic, no ring buffers. Just brings up I2C/I2S, configures
 * the CS43L22, fills a small ping-pong DMA buffer with a sine wave, and
 * keeps it refilled from the DMA half/full callbacks.
 *
 * Build:    make -f Makefile.tone
 * Flash:    make -f Makefile.tone flash
 *
 * If THIS sounds distorted in the headphones, the issue is in the
 * DAC/I2S/clock chain (not USB). If it's clean, the distortion when running
 * the USB firmware is in the USB streaming / sample-rate-feedback path.
 */

#include "main.h"
#include "audio_sync.h"
#include "audio_config.h"
#include "cs43l22.h"
#include "ringbuf.h"
#include <string.h>

/* The audio_sync code normally pulls these from usbd_audio.c. Provide stubs
 * so the linker is happy for this no-USB build. */
ringbuf_t audio_out_ring;
ringbuf_t audio_in_ring;
volatile uint32_t audio_out_freq         = AUDIO_OUT_FREQ_DEFAULT;
volatile uint32_t audio_fb_value_q10_14  = (AUDIO_OUT_FREQ_DEFAULT / 1000U) << 14;
void audio_on_sof(void)                              {}
void audio_on_speaker_alt_change(uint8_t alt)        { (void)alt; }
void audio_on_mic_alt_change    (uint8_t alt)        { (void)alt; }
void audio_on_rate_changed      (uint32_t new_freq)  { (void)new_freq; }

I2C_HandleTypeDef hi2c1;
I2S_HandleTypeDef hi2s2;     /* unused but referenced by audio_sync.c via extern */
I2S_HandleTypeDef hi2s3;
PCD_HandleTypeDef hpcd_USB_OTG_FS;   /* stub: never started in this build  */

/* DMA buffer: stereo, 16-bit. 2x 256 stereo samples gives half-callback
 * every ~2.7 ms at 48 kHz. */
#define BUF_STEREO   256U
#define BUF_INT16    (BUF_STEREO * 2U * 2U)   /* L+R per sample, ping+pong */
static int16_t dac_buf[BUF_INT16];

/* Q32 phase accumulator. Phase increment per sample for 440 Hz at 48 kHz:
 *   inc = 440 / 48000 * 2^32 = 39370534 */
static uint32_t phase = 0;
static const uint32_t phase_inc_440_at_48k = 39370534U;

/* Tiny integer sine using cubic approximation -- cheap, no float, ~0.5% THD. */
static int16_t sine_q15(uint32_t phase_q32)
{
    /* Map phase to one quadrant signed Q15 input in [-0x8000, 0x7FFF] then
     * use Bhaskara I sine approximation:
     *   sin(x) ~= 16 x (pi - x) / (5 pi^2 - 4 x (pi - x))   for x in [0, pi]
     * For speed, use a small LUT instead. */
    static const int16_t lut[65] = {
            0,  3211,  6392,  9512, 12539, 15446, 18204, 20787,
        23170, 25329, 27245, 28898, 30273, 31356, 32137, 32609,
        32767, 32609, 32137, 31356, 30273, 28898, 27245, 25329,
        23170, 20787, 18204, 15446, 12539,  9512,  6392,  3211,
            0, -3211, -6392, -9512,-12539,-15446,-18204,-20787,
       -23170,-25329,-27245,-28898,-30273,-31356,-32137,-32609,
       -32767,-32609,-32137,-31356,-30273,-28898,-27245,-25329,
       -23170,-20787,-18204,-15446,-12539, -9512, -6392, -3211,
            0
    };
    /* Top 6 bits = index, next 16 bits = fractional. Linear interp. */
    uint32_t idx  = phase_q32 >> 26;          /* 0..63 */
    uint32_t frac = (phase_q32 >> 10) & 0xFFFF;  /* Q16 */
    int32_t a = lut[idx];
    int32_t b = lut[idx + 1];
    return (int16_t)(a + (((b - a) * (int32_t)frac) >> 16));
}

static void fill_half(int16_t *dst, uint32_t n_stereo)
{
    for (uint32_t i = 0; i < n_stereo; i++) {
        int16_t v = sine_q15(phase);
        /* Scale down a bit so headphone level is comfortable. */
        v >>= 2;
        *dst++ = v;     /* L */
        *dst++ = v;     /* R */
        phase += phase_inc_440_at_48k;
    }
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance == SPI3) {
        fill_half(&dac_buf[0], BUF_STEREO);
        HAL_GPIO_TogglePin(LED_GPIO_Port, LED_BLUE_Pin);
    }
}
void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance == SPI3) {
        fill_half(&dac_buf[BUF_STEREO * 2U], BUF_STEREO);
    }
}
void HAL_I2S_RxHalfCpltCallback(I2S_HandleTypeDef *hi2s) { (void)hi2s; }
void HAL_I2S_RxCpltCallback    (I2S_HandleTypeDef *hi2s) { (void)hi2s; }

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
    osc.PLL.PLLM       = 8;
    osc.PLL.PLLN       = 336;
    osc.PLL.PLLP       = RCC_PLLP_DIV2;
    osc.PLL.PLLQ       = 7;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                       | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5) != HAL_OK) Error_Handler();
}

static void gpio_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    GPIO_InitTypeDef gp = {0};
    gp.Pin   = LED_GREEN_Pin | LED_ORANGE_Pin | LED_RED_Pin | LED_BLUE_Pin;
    gp.Mode  = GPIO_MODE_OUTPUT_PP;
    gp.Pull  = GPIO_NOPULL;
    gp.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED_GPIO_Port, &gp);
    HAL_GPIO_WritePin(LED_GPIO_Port,
        LED_GREEN_Pin | LED_ORANGE_Pin | LED_RED_Pin | LED_BLUE_Pin,
        GPIO_PIN_RESET);

    gp.Pin = CS43L22_RESET_Pin;
    HAL_GPIO_Init(CS43L22_RESET_Port, &gp);
    HAL_GPIO_WritePin(CS43L22_RESET_Port, CS43L22_RESET_Pin, GPIO_PIN_RESET);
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

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    gpio_init();
    i2c1_init();

    /* I2S3 + PLLI2S @ 48 kHz. */
    audio_sync_init(48000);

    /* CS43L22 */
    int rc = cs43l22_init(80);
    if (rc < 0) {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_RED_Pin, GPIO_PIN_SET);
    } else {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_GREEN_Pin, GPIO_PIN_SET);
    }
    cs43l22_play();

    /* Pre-fill the whole buffer. */
    fill_half(&dac_buf[0],              BUF_STEREO);
    fill_half(&dac_buf[BUF_STEREO * 2], BUF_STEREO);

    HAL_I2S_Transmit_DMA(&hi2s3, (uint16_t *)dac_buf, BUF_INT16);

    HAL_GPIO_WritePin(LED_GPIO_Port, LED_ORANGE_Pin, GPIO_PIN_SET);

    while (1) {
        HAL_Delay(500);
    }
}

void Error_Handler(void)
{
    __disable_irq();
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_RED_Pin, GPIO_PIN_SET);
    while (1) {}
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line) { (void)file; (void)line; }
#endif
