/* MSP -- the per-peripheral GPIO/clock/DMA/IRQ wiring HAL calls into during
 * HAL_xxx_Init(). One file for everything so the pin map is in a single
 * place.
 *
 * Discovery board peripheral pinout used here:
 *   I2C1  (CS43L22 control): PB6 SCL, PB9 SDA
 *   I2S3  (CS43L22 audio):   PC7 MCK, PC10 SCK, PC12 SD, PA4 WS
 *                            TX DMA = DMA1 Stream5 Ch0  (NB: see note below)
 *   I2S2  (PDM mic):         PB10 SCK (CLK_IN of MEMS), PC3 SD
 *                            RX DMA = DMA1 Stream3 Ch0
 *   USB OTG FS:              PA11 DM, PA12 DP, PA9 VBUS sense (pulled-up)
 *
 * NB: On STM32F407 the I2S3_TX maps to DMA1 Stream5/Channel0 *or*
 * DMA1 Stream7/Channel0. We use Stream5 here. (RM0090 §10.3.3 table.)
 * The vector table line for it is DMA1_Stream5_IRQHandler.
 */

#include "main.h"

DMA_HandleTypeDef hdma_i2s3_tx;
DMA_HandleTypeDef hdma_i2s2_rx;

/* -------------------------------------------------------------------------
 * HAL global
 * ------------------------------------------------------------------------- */
void HAL_MspInit(void)
{
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();

    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
}

/* -------------------------------------------------------------------------
 * I2C1 -- CS43L22 control plane
 * ------------------------------------------------------------------------- */
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance != I2C1) return;

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();

    GPIO_InitTypeDef gp = {0};
    gp.Pin       = GPIO_PIN_6 | GPIO_PIN_9;
    gp.Mode      = GPIO_MODE_AF_OD;
    gp.Pull      = GPIO_PULLUP;
    gp.Speed     = GPIO_SPEED_FREQ_HIGH;
    gp.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gp);
}

void HAL_I2C_MspDeInit(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance != I2C1) return;
    __HAL_RCC_I2C1_CLK_DISABLE();
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_6 | GPIO_PIN_9);
}

/* -------------------------------------------------------------------------
 * I2S2 (PDM mic, RX) and I2S3 (CS43L22, TX)
 * ------------------------------------------------------------------------- */
void HAL_I2S_MspInit(I2S_HandleTypeDef *hi2s)
{
    GPIO_InitTypeDef gp = {0};

    if (hi2s->Instance == SPI3) {
        __HAL_RCC_SPI3_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_GPIOC_CLK_ENABLE();

        /* PA4 = WS (LRCK)  AF6 */
        gp.Pin       = GPIO_PIN_4;
        gp.Mode      = GPIO_MODE_AF_PP;
        gp.Pull      = GPIO_NOPULL;
        gp.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
        gp.Alternate = GPIO_AF6_SPI3;
        HAL_GPIO_Init(GPIOA, &gp);

        /* PC7 = MCK AF6, PC10 = SCK AF6, PC12 = SD AF6 */
        gp.Pin       = GPIO_PIN_7 | GPIO_PIN_10 | GPIO_PIN_12;
        gp.Alternate = GPIO_AF6_SPI3;
        HAL_GPIO_Init(GPIOC, &gp);

        /* DMA1 Stream5 Channel0 -- I2S3_TX */
        __HAL_RCC_DMA1_CLK_ENABLE();
        hdma_i2s3_tx.Instance                 = DMA1_Stream5;
        hdma_i2s3_tx.Init.Channel             = DMA_CHANNEL_0;
        hdma_i2s3_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;
        hdma_i2s3_tx.Init.PeriphInc           = DMA_PINC_DISABLE;
        hdma_i2s3_tx.Init.MemInc              = DMA_MINC_ENABLE;
        hdma_i2s3_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
        hdma_i2s3_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
        hdma_i2s3_tx.Init.Mode                = DMA_CIRCULAR;
        hdma_i2s3_tx.Init.Priority            = DMA_PRIORITY_HIGH;
        hdma_i2s3_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
        HAL_DMA_Init(&hdma_i2s3_tx);
        __HAL_LINKDMA(hi2s, hdmatx, hdma_i2s3_tx);

        /* DAC TX is the most time-critical path -- underrunning this gives
         * the listener an immediate audible click. Keep at highest pri. */
        HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 1, 0);
        HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    }
    else if (hi2s->Instance == SPI2) {
        __HAL_RCC_SPI2_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();
        __HAL_RCC_GPIOC_CLK_ENABLE();

        /* PB10 = CK AF5 */
        gp.Pin       = GPIO_PIN_10;
        gp.Mode      = GPIO_MODE_AF_PP;
        gp.Pull      = GPIO_NOPULL;
        gp.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
        gp.Alternate = GPIO_AF5_SPI2;
        HAL_GPIO_Init(GPIOB, &gp);

        /* PC3 = SD AF5 (data from MEMS) */
        gp.Pin       = GPIO_PIN_3;
        gp.Alternate = GPIO_AF5_SPI2;
        HAL_GPIO_Init(GPIOC, &gp);

        /* DMA1 Stream3 Channel0 -- I2S2_RX */
        __HAL_RCC_DMA1_CLK_ENABLE();
        hdma_i2s2_rx.Instance                 = DMA1_Stream3;
        hdma_i2s2_rx.Init.Channel             = DMA_CHANNEL_0;
        hdma_i2s2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
        hdma_i2s2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;
        hdma_i2s2_rx.Init.MemInc              = DMA_MINC_ENABLE;
        hdma_i2s2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
        hdma_i2s2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
        hdma_i2s2_rx.Init.Mode                = DMA_CIRCULAR;
        hdma_i2s2_rx.Init.Priority            = DMA_PRIORITY_HIGH;
        hdma_i2s2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
        HAL_DMA_Init(&hdma_i2s2_rx);
        __HAL_LINKDMA(hi2s, hdmarx, hdma_i2s2_rx);

        /* PDM mic RX -- demoted below USB so the ~125 µs CIC filter does
         * not block isoc OUT packet reception. The mic has 32 ms of ring
         * buffering, so delaying its callback by 1 ms is harmless. */
        HAL_NVIC_SetPriority(DMA1_Stream3_IRQn, 3, 0);
        HAL_NVIC_EnableIRQ(DMA1_Stream3_IRQn);
    }
}

void HAL_I2S_MspDeInit(I2S_HandleTypeDef *hi2s)
{
    if (hi2s->Instance == SPI3) {
        HAL_DMA_DeInit(&hdma_i2s3_tx);
        HAL_NVIC_DisableIRQ(DMA1_Stream5_IRQn);
        __HAL_RCC_SPI3_CLK_DISABLE();
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_4);
        HAL_GPIO_DeInit(GPIOC, GPIO_PIN_7 | GPIO_PIN_10 | GPIO_PIN_12);
    } else if (hi2s->Instance == SPI2) {
        HAL_DMA_DeInit(&hdma_i2s2_rx);
        HAL_NVIC_DisableIRQ(DMA1_Stream3_IRQn);
        __HAL_RCC_SPI2_CLK_DISABLE();
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_10);
        HAL_GPIO_DeInit(GPIOC, GPIO_PIN_3);
    }
}

/* -------------------------------------------------------------------------
 * USB OTG FS  (PA11 DM, PA12 DP, PA9 VBUS sense)
 * ------------------------------------------------------------------------- */
void HAL_PCD_MspInit(PCD_HandleTypeDef *hpcd)
{
    if (hpcd->Instance != USB_OTG_FS) return;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USB_OTG_FS_CLK_ENABLE();

    GPIO_InitTypeDef gp = {0};

    gp.Pin       = GPIO_PIN_11 | GPIO_PIN_12;
    gp.Mode      = GPIO_MODE_AF_PP;
    gp.Pull      = GPIO_NOPULL;
    gp.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gp.Alternate = GPIO_AF10_OTG_FS;
    HAL_GPIO_Init(GPIOA, &gp);

    /* PA9 VBUS sense -- input, no pull (board has its own resistor divider). */
    gp.Pin  = GPIO_PIN_9;
    gp.Mode = GPIO_MODE_INPUT;
    gp.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gp);

    /* USB OTG_FS -- between DAC TX (1) and PDM RX (3). Isoc OUT packets
     * arrive every 1 ms; the PCD ISR must run promptly or IsoOUTIncomplete
     * fires and the host packet is lost. */
    HAL_NVIC_SetPriority(OTG_FS_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}

void HAL_PCD_MspDeInit(PCD_HandleTypeDef *hpcd)
{
    if (hpcd->Instance != USB_OTG_FS) return;
    __HAL_RCC_USB_OTG_FS_CLK_DISABLE();
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_9);
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
}
