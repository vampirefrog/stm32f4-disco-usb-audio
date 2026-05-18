/*
 * STM32F401 USB Audio Interface with Adaptive Rate Control
 * Solves USB/Audio clock domain synchronization issues
 */

#include "stm32f4xx_hal.h"
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_audio.h"
#include "usbd_audio_if.h"

/* Audio Configuration */
#define AUDIO_SAMPLE_RATE           48000
#define AUDIO_CHANNELS              2
#define AUDIO_BITS_PER_SAMPLE       16
#define AUDIO_FRAME_SIZE           (AUDIO_CHANNELS * AUDIO_BITS_PER_SAMPLE / 8)

/* Adaptive Buffer Configuration */
#define USB_BUFFER_SIZE            192    // 1ms USB packets at 48kHz stereo
#define AUDIO_BUFFER_SIZE          192    // 1ms audio buffer
#define RING_BUFFER_SIZE           1920   // 10ms ring buffer (safety margin)
#define TARGET_FILL_LEVEL          960    // Target 5ms fill level
#define MIN_FILL_LEVEL             384    // Minimum 2ms
#define MAX_FILL_LEVEL             1536   // Maximum 8ms

/* Clock Adjustment Limits */
#define MAX_FREQ_ADJUSTMENT        200    // ±200 Hz adjustment range
#define ADJUSTMENT_STEP            10     // Frequency adjustment step
#define STABILITY_THRESHOLD        50     // Samples for stability detection

/* Buffer Management Structure */
typedef struct {
    int16_t buffer[RING_BUFFER_SIZE];
    volatile uint32_t write_ptr;
    volatile uint32_t read_ptr;
    volatile uint32_t fill_level;
    volatile int32_t underruns;
    volatile int32_t overruns;
} ring_buffer_t;

/* Adaptive Clock Control */
typedef struct {
    int32_t current_adjustment;    // Current frequency adjustment in Hz
    int32_t target_adjustment;     // Target frequency adjustment
    uint32_t stability_counter;    // Counter for stable operation
    uint32_t last_adjustment_time; // Time of last adjustment
    float error_integrator;        // PID controller integrator
    float last_error;             // Previous error for derivative
} adaptive_clock_t;

/* Global Variables */
static ring_buffer_t usb_to_audio_ring;
static ring_buffer_t audio_to_usb_ring;
static adaptive_clock_t clock_control;

/* USB and Audio Buffers */
static int16_t usb_rx_buffer[USB_BUFFER_SIZE];
static int16_t usb_tx_buffer[USB_BUFFER_SIZE];
static int16_t audio_rx_buffer[AUDIO_BUFFER_SIZE * 2];  // Double buffer
static int16_t audio_tx_buffer[AUDIO_BUFFER_SIZE * 2];  // Double buffer

/* State Variables */
static volatile uint32_t usb_packets_received = 0;
static volatile uint32_t audio_callbacks_processed = 0;
static volatile uint8_t audio_buffer_toggle = 0;

/* Peripheral Handles */
extern USBD_HandleTypeDef hUsbDeviceFS;
extern I2S_HandleTypeDef hi2s2;
extern I2S_HandleTypeDef hi2s3;
extern TIM_HandleTypeDef htim2;  // For precise timing measurements

/* Function Prototypes */
static void ring_buffer_init(ring_buffer_t* rb);
static uint32_t ring_buffer_write(ring_buffer_t* rb, int16_t* data, uint32_t samples);
static uint32_t ring_buffer_read(ring_buffer_t* rb, int16_t* data, uint32_t samples);
static uint32_t ring_buffer_available(ring_buffer_t* rb);
static void adaptive_clock_init(adaptive_clock_t* ac);
static void adaptive_clock_update(adaptive_clock_t* ac, int32_t buffer_error);
static void adjust_audio_clock(int32_t adjustment_hz);
static void audio_sync_monitor(void);

/* Ring Buffer Implementation */
static void ring_buffer_init(ring_buffer_t* rb)
{
    rb->write_ptr = 0;
    rb->read_ptr = 0;
    rb->fill_level = 0;
    rb->underruns = 0;
    rb->overruns = 0;
    memset(rb->buffer, 0, sizeof(rb->buffer));
}

static uint32_t ring_buffer_write(ring_buffer_t* rb, int16_t* data, uint32_t samples)
{
    uint32_t written = 0;
    
    __disable_irq();
    
    for (uint32_t i = 0; i < samples; i++) {
        if (rb->fill_level < RING_BUFFER_SIZE) {
            rb->buffer[rb->write_ptr] = data[i];
            rb->write_ptr = (rb->write_ptr + 1) % RING_BUFFER_SIZE;
            rb->fill_level++;
            written++;
        } else {
            rb->overruns++;
            break;  // Buffer full
        }
    }
    
    __enable_irq();
    return written;
}

static uint32_t ring_buffer_read(ring_buffer_t* rb, int16_t* data, uint32_t samples)
{
    uint32_t read = 0;
    
    __disable_irq();
    
    for (uint32_t i = 0; i < samples; i++) {
        if (rb->fill_level > 0) {
            data[i] = rb->buffer[rb->read_ptr];
            rb->read_ptr = (rb->read_ptr + 1) % RING_BUFFER_SIZE;
            rb->fill_level--;
            read++;
        } else {
            rb->underruns++;
            data[i] = 0;  // Insert silence on underrun
        }
    }
    
    __enable_irq();
    return read;
}

static uint32_t ring_buffer_available(ring_buffer_t* rb)
{
    return rb->fill_level;
}

/* Adaptive Clock Control Implementation */
static void adaptive_clock_init(adaptive_clock_t* ac)
{
    ac->current_adjustment = 0;
    ac->target_adjustment = 0;
    ac->stability_counter = 0;
    ac->last_adjustment_time = 0;
    ac->error_integrator = 0.0f;
    ac->last_error = 0.0f;
}

static void adaptive_clock_update(adaptive_clock_t* ac, int32_t buffer_error)
{
    // PID Controller Parameters
    const float Kp = 0.1f;   // Proportional gain
    const float Ki = 0.001f; // Integral gain  
    const float Kd = 0.05f;  // Derivative gain
    
    float error = (float)buffer_error;
    
    // Update integrator with windup protection
    ac->error_integrator += error * Ki;
    if (ac->error_integrator > MAX_FREQ_ADJUSTMENT) {
        ac->error_integrator = MAX_FREQ_ADJUSTMENT;
    } else if (ac->error_integrator < -MAX_FREQ_ADJUSTMENT) {
        ac->error_integrator = -MAX_FREQ_ADJUSTMENT;
    }
    
    // Calculate derivative
    float derivative = error - ac->last_error;
    ac->last_error = error;
    
    // PID output
    float output = (error * Kp) + ac->error_integrator + (derivative * Kd);
    
    // Limit adjustment range
    if (output > MAX_FREQ_ADJUSTMENT) output = MAX_FREQ_ADJUSTMENT;
    if (output < -MAX_FREQ_ADJUSTMENT) output = -MAX_FREQ_ADJUSTMENT;
    
    ac->target_adjustment = (int32_t)output;
    
    // Smooth adjustment transitions
    if (abs(ac->target_adjustment - ac->current_adjustment) > ADJUSTMENT_STEP) {
        if (ac->target_adjustment > ac->current_adjustment) {
            ac->current_adjustment += ADJUSTMENT_STEP;
        } else {
            ac->current_adjustment -= ADJUSTMENT_STEP;
        }
    } else {
        ac->current_adjustment = ac->target_adjustment;
    }
    
    // Apply clock adjustment
    adjust_audio_clock(ac->current_adjustment);
    
    // Track stability
    if (abs(buffer_error) < STABILITY_THRESHOLD) {
        ac->stability_counter++;
    } else {
        ac->stability_counter = 0;
    }
}

/* Audio Clock Adjustment via PLLI2S */
static void adjust_audio_clock(int32_t adjustment_hz)
{
    static int32_t last_adjustment = 0;
    
    if (adjustment_hz == last_adjustment) return;  // No change needed
    
    // Calculate new PLLI2S_N value for frequency adjustment
    // Base frequency: 48000 Hz
    // PLLI2S equation: f_out = (HSE * PLLI2S_N) / (PLLI2S_M * PLLI2S_R)
    
    uint32_t target_freq = AUDIO_SAMPLE_RATE + adjustment_hz;
    uint32_t plli2s_n = (target_freq * 2 * 8) / (HSE_VALUE / 1000000);  // Simplified calculation
    
    // Clamp PLLI2S_N to valid range (50-432)
    if (plli2s_n < 50) plli2s_n = 50;
    if (plli2s_n > 432) plli2s_n = 432;
    
    // Reconfigure PLLI2S
    RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};
    PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_I2S;
    PeriphClkInitStruct.PLLI2S.PLLI2SN = plli2s_n;
    PeriphClkInitStruct.PLLI2S.PLLI2SR = 2;
    
    // Temporarily disable I2S during clock change
    HAL_I2S_DMAStop(&hi2s2);
    HAL_I2S_DMAStop(&hi2s3);
    
    HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct);
    
    // Restart I2S
    HAL_I2S_Receive_DMA(&hi2s2, (uint16_t*)audio_rx_buffer, AUDIO_BUFFER_SIZE * 2);
    HAL_I2S_Transmit_DMA(&hi2s3, (uint16_t*)audio_tx_buffer, AUDIO_BUFFER_SIZE * 2);
    
    last_adjustment = adjustment_hz;
}

/* Audio Synchronization Monitor */
static void audio_sync_monitor(void)
{
    static uint32_t last_monitor_time = 0;
    uint32_t current_time = HAL_GetTick();
    
    // Run monitor every 10ms
    if (current_time - last_monitor_time >= 10) {
        last_monitor_time = current_time;
        
        // Check USB to Audio path
        int32_t usb_to_audio_error = (int32_t)usb_to_audio_ring.fill_level - TARGET_FILL_LEVEL;
        adaptive_clock_update(&clock_control, usb_to_audio_error);
        
        // Emergency actions for severe under/overruns
        if (usb_to_audio_ring.fill_level < MIN_FILL_LEVEL) {
            // Insert silence to prevent underrun crackling
            int16_t silence[AUDIO_FRAME_SIZE] = {0};
            ring_buffer_write(&usb_to_audio_ring, silence, AUDIO_FRAME_SIZE);
        } else if (usb_to_audio_ring.fill_level > MAX_FILL_LEVEL) {
            // Drop samples to prevent overrun
            int16_t dummy[AUDIO_FRAME_SIZE];
            ring_buffer_read(&usb_to_audio_ring, dummy, AUDIO_FRAME_SIZE);
        }
    }
}

/* USB Audio Data Reception (from host) */
int8_t USBD_AUDIO_SOF(USBD_HandleTypeDef *pdev)
{
    static uint32_t packet_counter = 0;
    
    // This is called every USB frame (1ms)
    // Request audio data from host if available
    if (packet_counter++ % 1 == 0) {  // Every frame
        // Trigger USB audio data request
        // This would be handled by USB Audio Class driver
    }
    
    return USBD_OK;
}

/* Process USB Audio Data (called by USB Audio Class) */
void USB_Audio_DataOut(uint8_t* data, uint32_t length)
{
    usb_packets_received++;
    
    // Convert USB data to 16-bit samples and write to ring buffer
    int16_t* samples = (int16_t*)data;
    uint32_t sample_count = length / sizeof(int16_t);
    
    ring_buffer_write(&usb_to_audio_ring, samples, sample_count);
}

/* Process USB Audio Data In (to host) */
uint32_t USB_Audio_DataIn(uint8_t* data, uint32_t max_length)
{
    uint32_t samples_to_send = max_length / sizeof(int16_t);
    
    // Read from audio-to-USB ring buffer
    uint32_t samples_read = ring_buffer_read(&audio_to_usb_ring, (int16_t*)data, samples_to_send);
    
    // If not enough samples, pad with last sample (better than silence)
    if (samples_read < samples_to_send) {
        int16_t last_sample = samples_read > 0 ? ((int16_t*)data)[samples_read-1] : 0;
        for (uint32_t i = samples_read; i < samples_to_send; i++) {
            ((int16_t*)data)[i] = last_sample;
        }
        samples_read = samples_to_send;
    }
    
    return samples_read * sizeof(int16_t);
}

/* Audio DMA Callbacks */
void HAL_I2S_RxHalfCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance == SPI2) {
        // Process first half of receive buffer
        // Convert MEMS mic data and write to audio-to-USB ring buffer
        for (int i = 0; i < AUDIO_BUFFER_SIZE/2; i++) {
            int16_t mic_sample = audio_rx_buffer[i];
            // Convert mono to stereo
            int16_t stereo_samples[2] = {mic_sample, mic_sample};
            ring_buffer_write(&audio_to_usb_ring, stereo_samples, 2);
        }
        audio_callbacks_processed++;
    }
}

void HAL_I2S_RxCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance == SPI2) {
        // Process second half of receive buffer
        for (int i = AUDIO_BUFFER_SIZE/2; i < AUDIO_BUFFER_SIZE; i++) {
            int16_t mic_sample = audio_rx_buffer[i];
            int16_t stereo_samples[2] = {mic_sample, mic_sample};
            ring_buffer_write(&audio_to_usb_ring, stereo_samples, 2);
        }
        audio_callbacks_processed++;
    }
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance == SPI3) {
        // Fill first half of transmit buffer from USB-to-audio ring buffer
        ring_buffer_read(&usb_to_audio_ring, &audio_tx_buffer[0], AUDIO_BUFFER_SIZE/2);
    }
}

void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance == SPI3) {
        // Fill second half of transmit buffer from USB-to-audio ring buffer
        ring_buffer_read(&usb_to_audio_ring, &audio_tx_buffer[AUDIO_BUFFER_SIZE/2], AUDIO_BUFFER_SIZE/2);
    }
}

/* Main Application */
int main(void)
{
    /* MCU Configuration */
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_DMA_Init();
    MX_I2S2_Init();
    MX_I2S3_Init();
    MX_TIM2_Init();  // For timing measurements
    MX_USB_DEVICE_Init();

    /* Initialize synchronization system */
    ring_buffer_init(&usb_to_audio_ring);
    ring_buffer_init(&audio_to_usb_ring);
    adaptive_clock_init(&clock_control);

    /* Pre-fill USB-to-audio buffer to target level */
    int16_t silence[TARGET_FILL_LEVEL] = {0};
    ring_buffer_write(&usb_to_audio_ring, silence, TARGET_FILL_LEVEL);

    /* Start audio streaming */
    HAL_I2S_Receive_DMA(&hi2s2, (uint16_t*)audio_rx_buffer, AUDIO_BUFFER_SIZE * 2);
    HAL_I2S_Transmit_DMA(&hi2s3, (uint16_t*)audio_tx_buffer, AUDIO_BUFFER_SIZE * 2);

    while (1)
    {
        /* Run synchronization monitor */
        audio_sync_monitor();
        
        /* Optional: Debug output */
        static uint32_t last_debug = 0;
        if (HAL_GetTick() - last_debug > 1000) {
            last_debug = HAL_GetTick();
            // Debug info could be sent over UART
            // printf("Fill: %d, Adj: %d, U/O: %d/%d\n", 
            //        usb_to_audio_ring.fill_level, 
            //        clock_control.current_adjustment,
            //        usb_to_audio_ring.underruns,
            //        usb_to_audio_ring.overruns);
        }
        
        HAL_Delay(1);
    }
}

/* Timer for precise timing measurements */
static void MX_TIM2_Init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 83;  // 1MHz timer clock
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = 0xFFFFFFFF;
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_Base_Init(&htim2);

    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig);
    
    HAL_TIM_Base_Start(&htim2);
}
