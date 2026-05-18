#include "main.h"
#include "stm32f4xx_it.h"

/* DMA handles defined in stm32f4xx_hal_msp.c */
extern DMA_HandleTypeDef hdma_i2s3_tx;
extern DMA_HandleTypeDef hdma_i2s2_rx;

/* -------------------------------------------------------------------------
 * Cortex-M4 fault and system handlers
 * ------------------------------------------------------------------------- */
void NMI_Handler(void)        { while (1) { } }
void HardFault_Handler(void)  { while (1) { } }
void MemManage_Handler(void)  { while (1) { } }
void BusFault_Handler(void)   { while (1) { } }
void UsageFault_Handler(void) { while (1) { } }
void SVC_Handler(void)        { }
void DebugMon_Handler(void)   { }
void PendSV_Handler(void)     { }

void SysTick_Handler(void)
{
    HAL_IncTick();
}

/* -------------------------------------------------------------------------
 * Peripheral handlers
 * ------------------------------------------------------------------------- */
void OTG_FS_IRQHandler(void)
{
    HAL_PCD_IRQHandler(&hpcd_USB_OTG_FS);
}

void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_i2s3_tx);
}

void DMA1_Stream3_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_i2s2_rx);
}
