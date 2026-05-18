#ifndef STM32F4xx_IT_H
#define STM32F4xx_IT_H
#ifdef __cplusplus
extern "C" {
#endif

void NMI_Handler(void);
void HardFault_Handler(void);
void MemManage_Handler(void);
void BusFault_Handler(void);
void UsageFault_Handler(void);
void SVC_Handler(void);
void DebugMon_Handler(void);
void PendSV_Handler(void);
void SysTick_Handler(void);

void OTG_FS_IRQHandler(void);
void DMA1_Stream5_IRQHandler(void);   /* I2S3 TX DMA  -- CS43L22 out */
void DMA1_Stream3_IRQHandler(void);   /* I2S2 RX DMA  -- PDM mic in  */

#ifdef __cplusplus
}
#endif
#endif
