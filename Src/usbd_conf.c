/* Glue between the USB Device Library and the STM32 HAL PCD driver.
 *
 * Two halves:
 *   - HAL_PCD_xxx callbacks  -> forward into USBD_LL_xxx
 *   - USBD_LL_xxx functions  -> wrap HAL_PCD_xxx
 *
 * Endpoint allocation:
 *   EP0:  control, 64 B
 *   EP1 OUT:  audio data from host (speaker)        max ~196 B/frame
 *   EP1 IN :  feedback (async only), 3 B/frame
 *   EP2 IN :  audio data to host (mic)              32 B/frame
 *
 * F407 OTG_FS has 1.25 KB of FIFO RAM split between RX FIFO and per-EP
 * TX FIFOs. The numbers below are in 32-bit words.
 */

#include "main.h"
#include "usbd_core.h"
#include "usbd_conf.h"
#include "audio_config.h"

PCD_HandleTypeDef hpcd_USB_OTG_FS;

/* -------------------------------------------------------------------------
 * HAL_PCD callbacks  ->  USBD_LL_*
 * ------------------------------------------------------------------------- */
void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_SetupStage((USBD_HandleTypeDef *)hpcd->pData, (uint8_t *)hpcd->Setup);
}
void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_DataOutStage((USBD_HandleTypeDef *)hpcd->pData, epnum, hpcd->OUT_ep[epnum].xfer_buff);
}
void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_DataInStage((USBD_HandleTypeDef *)hpcd->pData, epnum, hpcd->IN_ep[epnum].xfer_buff);
}
void HAL_PCD_SOFCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_SOF((USBD_HandleTypeDef *)hpcd->pData);
}
void HAL_PCD_ResetCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_SpeedTypeDef speed = USBD_SPEED_FULL;
    USBD_LL_SetSpeed((USBD_HandleTypeDef *)hpcd->pData, speed);
    USBD_LL_Reset((USBD_HandleTypeDef *)hpcd->pData);
}
void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_Suspend((USBD_HandleTypeDef *)hpcd->pData);
}
void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_Resume((USBD_HandleTypeDef *)hpcd->pData);
}
void HAL_PCD_ISOOUTIncompleteCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_IsoOUTIncomplete((USBD_HandleTypeDef *)hpcd->pData, epnum);
}
void HAL_PCD_ISOINIncompleteCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_IsoINIncomplete((USBD_HandleTypeDef *)hpcd->pData, epnum);
}
void HAL_PCD_ConnectCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_DevConnected((USBD_HandleTypeDef *)hpcd->pData);
}
void HAL_PCD_DisconnectCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_DevDisconnected((USBD_HandleTypeDef *)hpcd->pData);
}

/* -------------------------------------------------------------------------
 * USBD_LL_*  ->  HAL_PCD_*
 * ------------------------------------------------------------------------- */
USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *pdev)
{
    hpcd_USB_OTG_FS.Instance                     = USB_OTG_FS;
    hpcd_USB_OTG_FS.Init.dev_endpoints           = 4;
    hpcd_USB_OTG_FS.Init.speed                   = PCD_SPEED_FULL;
    hpcd_USB_OTG_FS.Init.dma_enable              = DISABLE;
    hpcd_USB_OTG_FS.Init.phy_itface              = PCD_PHY_EMBEDDED;
    hpcd_USB_OTG_FS.Init.Sof_enable              = ENABLE;       /* we need SOF */
    hpcd_USB_OTG_FS.Init.low_power_enable        = DISABLE;
    hpcd_USB_OTG_FS.Init.vbus_sensing_enable     = ENABLE;
    hpcd_USB_OTG_FS.Init.use_dedicated_ep1       = DISABLE;

    if (HAL_PCD_Init(&hpcd_USB_OTG_FS) != HAL_OK) {
        Error_Handler();
    }

    hpcd_USB_OTG_FS.pData = pdev;
    pdev->pData = &hpcd_USB_OTG_FS;

    /* FIFO sizes in *words* (4 bytes). F407 OTG_FS has 1.25 KB = 320 words
     * of FIFO RAM to share between RX (one shared) and per-EP TX. The RX
     * FIFO must fit (max_pkt/4 + 1)*2 + 10 words for the largest OUT
     * packet plus headers. Our max OUT packet is 388 B = 97 words, so we
     * need 97*2 + ~12 = 206 words minimum. We allocate 256 to give 2.5
     * packets of slack -- the previous 128 was undersized and caused
     * ~6%% isoc OUT packet drops. */
    HAL_PCDEx_SetRxFiFo (&hpcd_USB_OTG_FS, 0x100); /* RX FIFO  shared   256 W */
    HAL_PCDEx_SetTxFiFo (&hpcd_USB_OTG_FS, 0, 0x20); /* EP0 IN  control   32 W */
    HAL_PCDEx_SetTxFiFo (&hpcd_USB_OTG_FS, 1, 0x10); /* EP1 IN  feedback  16 W */
    HAL_PCDEx_SetTxFiFo (&hpcd_USB_OTG_FS, 2, 0x10); /* EP2 IN  mic       16 W */
    /* total = 256 + 32 + 16 + 16 = 320 W = full FIFO RAM */

    return USBD_OK;
}
USBD_StatusTypeDef USBD_LL_DeInit       (USBD_HandleTypeDef *pdev)                  { HAL_PCD_DeInit       (pdev->pData); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_Start        (USBD_HandleTypeDef *pdev)                  { HAL_PCD_Start        (pdev->pData); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_Stop         (USBD_HandleTypeDef *pdev)                  { HAL_PCD_Stop         (pdev->pData); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_OpenEP       (USBD_HandleTypeDef *pdev, uint8_t ep, uint8_t type, uint16_t mps) { HAL_PCD_EP_Open(pdev->pData, ep, mps, type); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_CloseEP      (USBD_HandleTypeDef *pdev, uint8_t ep)      { HAL_PCD_EP_Close     (pdev->pData, ep); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_FlushEP      (USBD_HandleTypeDef *pdev, uint8_t ep)      { HAL_PCD_EP_Flush     (pdev->pData, ep); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_StallEP      (USBD_HandleTypeDef *pdev, uint8_t ep)      { HAL_PCD_EP_SetStall  (pdev->pData, ep); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_ClearStallEP (USBD_HandleTypeDef *pdev, uint8_t ep)      { HAL_PCD_EP_ClrStall  (pdev->pData, ep); return USBD_OK; }
uint8_t            USBD_LL_IsStallEP    (USBD_HandleTypeDef *pdev, uint8_t ep)
{
    PCD_HandleTypeDef *h = pdev->pData;
    return (ep & 0x80U) ? h->IN_ep[ep & 0x7FU].is_stall : h->OUT_ep[ep & 0x7FU].is_stall;
}
USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *pdev, uint8_t addr)    { HAL_PCD_SetAddress   (pdev->pData, addr); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_Transmit     (USBD_HandleTypeDef *pdev, uint8_t ep, uint8_t *p, uint32_t len) { HAL_PCD_EP_Transmit(pdev->pData, ep, p, len); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *pdev, uint8_t ep, uint8_t *p, uint32_t len){ HAL_PCD_EP_Receive (pdev->pData, ep, p, len); return USBD_OK; }
uint32_t           USBD_LL_GetRxDataSize(USBD_HandleTypeDef *pdev, uint8_t ep)      { return HAL_PCD_EP_GetRxCount(pdev->pData, ep); }
void               USBD_LL_Delay        (uint32_t ms)                               { HAL_Delay(ms); }

/* malloc/free for the library (we don't use them but the symbols must exist). */
void *USBD_static_malloc(uint32_t size) { static uint32_t mem[1024 / 4]; (void)size; return mem; }
void  USBD_static_free  (void *p)       { (void)p; }
