#include "usbd_desc.h"
#include "usbd_core.h"
#include "usbd_conf.h"

#define USBD_VID            0x0483U     /* STMicroelectronics  */
#define USBD_PID            0x5740U     /* sample PID, reused  */
#define USBD_LANGID_STRING  0x0409U     /* en-US               */
#define USBD_MANUFACTURER   "STM32F4-Discovery"
#define USBD_PRODUCT        "STM32F4Disco"
#define USBD_CONFIG_STR     "UAC1 Speaker + Mic"
#define USBD_INTERFACE_STR  "Audio Streaming"
#define USBD_SERIAL_DEFAULT "0000-DISCO-AUDIO"

static uint8_t *AUDIO_Desc_DeviceDesc          (USBD_SpeedTypeDef speed, uint16_t *length);
static uint8_t *AUDIO_Desc_LangIDStrDescriptor (USBD_SpeedTypeDef speed, uint16_t *length);
static uint8_t *AUDIO_Desc_ManufacturerStr     (USBD_SpeedTypeDef speed, uint16_t *length);
static uint8_t *AUDIO_Desc_ProductStr          (USBD_SpeedTypeDef speed, uint16_t *length);
static uint8_t *AUDIO_Desc_SerialStr           (USBD_SpeedTypeDef speed, uint16_t *length);
static uint8_t *AUDIO_Desc_ConfigStr           (USBD_SpeedTypeDef speed, uint16_t *length);
static uint8_t *AUDIO_Desc_InterfaceStr        (USBD_SpeedTypeDef speed, uint16_t *length);

USBD_DescriptorsTypeDef AUDIO_Desc = {
    AUDIO_Desc_DeviceDesc,
    AUDIO_Desc_LangIDStrDescriptor,
    AUDIO_Desc_ManufacturerStr,
    AUDIO_Desc_ProductStr,
    AUDIO_Desc_SerialStr,
    AUDIO_Desc_ConfigStr,
    AUDIO_Desc_InterfaceStr,
};

/* -------------------------------------------------------------------------
 * Standard device descriptor
 * ------------------------------------------------------------------------- */
__ALIGN_BEGIN static uint8_t USBD_DeviceDesc[USB_LEN_DEV_DESC] __ALIGN_END = {
    0x12,                       /* bLength             */
    USB_DESC_TYPE_DEVICE,       /* bDescriptorType     */
    0x00, 0x02,                 /* bcdUSB 2.00         */
    0x00,                       /* bDeviceClass (defined per-interface) */
    0x00,                       /* bDeviceSubClass     */
    0x00,                       /* bDeviceProtocol     */
    USB_MAX_EP0_SIZE,           /* bMaxPacketSize0     */
    LOBYTE(USBD_VID), HIBYTE(USBD_VID),
    LOBYTE(USBD_PID), HIBYTE(USBD_PID),
    0x00, 0x02,                 /* bcdDevice 2.00      */
    USBD_IDX_MFC_STR,
    USBD_IDX_PRODUCT_STR,
    USBD_IDX_SERIAL_STR,
    USBD_MAX_NUM_CONFIGURATION
};

__ALIGN_BEGIN static uint8_t USBD_LangIDDesc[USB_LEN_LANGID_STR_DESC] __ALIGN_END = {
    USB_LEN_LANGID_STR_DESC,
    USB_DESC_TYPE_STRING,
    LOBYTE(USBD_LANGID_STRING), HIBYTE(USBD_LANGID_STRING),
};

__ALIGN_BEGIN static uint8_t USBD_StrDesc[USBD_MAX_STR_DESC_SIZ] __ALIGN_END;
__ALIGN_BEGIN static uint8_t USBD_SerialString[26] __ALIGN_END = {
    26, USB_DESC_TYPE_STRING,
};

/* -------------------------------------------------------------------------
 * String descriptor helpers
 * ------------------------------------------------------------------------- */
static void IntToUnicode(uint32_t value, uint8_t *pbuf, uint8_t len)
{
    for (uint8_t idx = 0; idx < len; idx++) {
        uint8_t nibble = (value >> 28) & 0xFU;
        pbuf[2*idx]     = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
        pbuf[2*idx + 1] = 0;
        value <<= 4;
    }
}

static void Get_SerialNum(void)
{
    uint32_t d0 = *(uint32_t *)(UID_BASE);
    uint32_t d1 = *(uint32_t *)(UID_BASE + 4);
    uint32_t d2 = *(uint32_t *)(UID_BASE + 8);
    d0 += d2;
    if (d0 != 0) {
        IntToUnicode(d0, &USBD_SerialString[2], 8);
        IntToUnicode(d1, &USBD_SerialString[18], 4);
    }
}

/* -------------------------------------------------------------------------
 * Descriptor callbacks (signatures from USBD_DescriptorsTypeDef)
 * ------------------------------------------------------------------------- */
static uint8_t *AUDIO_Desc_DeviceDesc(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    *length = sizeof(USBD_DeviceDesc);
    return USBD_DeviceDesc;
}

static uint8_t *AUDIO_Desc_LangIDStrDescriptor(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    *length = sizeof(USBD_LangIDDesc);
    return USBD_LangIDDesc;
}

static uint8_t *AUDIO_Desc_ProductStr(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)USBD_PRODUCT, USBD_StrDesc, length);
    return USBD_StrDesc;
}

static uint8_t *AUDIO_Desc_ManufacturerStr(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)USBD_MANUFACTURER, USBD_StrDesc, length);
    return USBD_StrDesc;
}

static uint8_t *AUDIO_Desc_SerialStr(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    *length = sizeof(USBD_SerialString);
    Get_SerialNum();
    return USBD_SerialString;
}

static uint8_t *AUDIO_Desc_ConfigStr(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)USBD_CONFIG_STR, USBD_StrDesc, length);
    return USBD_StrDesc;
}

static uint8_t *AUDIO_Desc_InterfaceStr(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)USBD_INTERFACE_STR, USBD_StrDesc, length);
    return USBD_StrDesc;
}
