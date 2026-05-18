/*
 * USB Audio Class Descriptors for STM32F401 Audio Interface
 * usbd_desc.c and usbd_audio_desc.c
 */

#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_conf.h"

/* USB Device Descriptor */
#define USBD_VID                    0x0483  // STMicroelectronics VID
#define USBD_PID                    0x5730  // Audio Device PID
#define USBD_LANGID_STRING          0x409   // English US
#define USBD_MANUFACTURER_STRING    "STMicroelectronics"
#define USBD_PRODUCT_STRING         "STM32 Audio Interface"
#define USBD_SERIALNUMBER_STRING    "00000000001A"
#define USBD_CONFIGURATION_STRING   "Audio Config"
#define USBD_INTERFACE_STRING       "Audio Interface"

/* USB Audio Configuration */
#define USBD_AUDIO_FREQ             48000
#define USBD_AUDIO_INPUT_CHANNELS   1      // Mono microphone input
#define USBD_AUDIO_OUTPUT_CHANNELS  2      // Stereo output
#define USBD_AUDIO_SAMPLE_SIZE      16     // 16-bit samples

/* Descriptor Lengths */
#define USB_DEVICE_DESCRIPTOR_TYPE              0x01
#define USB_CONFIGURATION_DESCRIPTOR_TYPE       0x02
#define USB_STRING_DESCRIPTOR_TYPE              0x03
#define USB_INTERFACE_DESCRIPTOR_TYPE           0x04
#define USB_ENDPOINT_DESCRIPTOR_TYPE            0x05

#define AUDIO_INTERFACE_DESC_SIZE               0x09
#define USB_AUDIO_DESC_SIZ                      0x09
#define AUDIO_STANDARD_ENDPOINT_DESC_SIZE       0x09
#define AUDIO_STREAMING_ENDPOINT_DESC_SIZE      0x07

#define AUDIO_DESCRIPTOR_TYPE                   0x21
#define USB_DEVICE_CLASS_AUDIO                  0x01
#define AUDIO_SUBCLASS_AUDIOCONTROL             0x01
#define AUDIO_SUBCLASS_AUDIOSTREAMING           0x02
#define AUDIO_PROTOCOL_UNDEFINED                0x00
#define AUDIO_STREAMING_GENERAL                 0x01
#define AUDIO_STREAMING_FORMAT_TYPE             0x02

/* Audio Control Interface Descriptor Subtypes */
#define AUDIO_CONTROL_HEADER                    0x01
#define AUDIO_CONTROL_INPUT_TERMINAL            0x02
#define AUDIO_CONTROL_OUTPUT_TERMINAL           0x03
#define AUDIO_CONTROL_MIXER_UNIT                0x04
#define AUDIO_CONTROL_SELECTOR_UNIT             0x05
#define AUDIO_CONTROL_FEATURE_UNIT              0x06
#define AUDIO_CONTROL_PROCESSING_UNIT           0x07
#define AUDIO_CONTROL_EXTENSION_UNIT            0x08

#define AUDIO_INPUT_TERMINAL_DESC_SIZE          0x0C
#define AUDIO_OUTPUT_TERMINAL_DESC_SIZE         0x09
#define AUDIO_STREAMING_INTERFACE_DESC_SIZE     0x07

#define AUDIO_CONTROL_MUTE                      0x0001
#define AUDIO_CONTROL_VOLUME                    0x0002

#define AUDIO_FORMAT_TYPE_I                     0x01
#define AUDIO_FORMAT_TYPE_III                   0x03

#define USB_ENDPOINT_TYPE_ISOCHRONOUS           0x01
#define AUDIO_ENDPOINT_GENERAL                  0x01

/* Terminal Types */
#define AUDIO_TERMINAL_TYPE_USB_STREAMING       0x0101
#define AUDIO_TERMINAL_TYPE_OUTPUT_SPEAKER      0x0301
#define AUDIO_TERMINAL_TYPE_INPUT_MICROPHONE    0x0201

/* Complete USB Audio Device Descriptor */
__ALIGN_BEGIN uint8_t USBD_AUDIO_DeviceDesc[USB_LEN_DEV_DESC] __ALIGN_END = {
    0x12,                       /* bLength */
    USB_DESC_TYPE_DEVICE,       /* bDescriptorType */
    0x00, 0x02,                 /* bcdUSB = 2.00 */
    0x00,                       /* bDeviceClass */
    0x00,                       /* bDeviceSubClass */
    0x00,                       /* bDeviceProtocol */
    USB_MAX_EP0_SIZE,           /* bMaxPacketSize */
    LOBYTE(USBD_VID), HIBYTE(USBD_VID),     /* idVendor */
    LOBYTE(USBD_PID), HIBYTE(USBD_PID),     /* idProduct */
    0x00, 0x02,                 /* bcdDevice rel. 2.00 */
    USBD_IDX_MFC_STR,           /* Index of manufacturer string */
    USBD_IDX_PRODUCT_STR,       /* Index of product string */
    USBD_IDX_SERIAL_STR,        /* Index of serial number string */
    USBD_MAX_NUM_CONFIGURATION  /* bNumConfigurations */
};

/* USB Audio Configuration Descriptor */
__ALIGN_BEGIN uint8_t USBD_AUDIO_CfgDesc[USB_AUDIO_CONFIG_DESC_SIZ] __ALIGN_END = {
    /* Configuration 1 */
    0x09,                                 /* bLength */
    USB_DESC_TYPE_CONFIGURATION,          /* bDescriptorType */
    LOBYTE(USB_AUDIO_CONFIG_DESC_SIZ),    /* wTotalLength */
    HIBYTE(USB_AUDIO_CONFIG_DESC_SIZ),
    0x03,                                 /* bNumInterfaces: 3 interfaces */
    0x01,                                 /* bConfigurationValue */
    0x00,                                 /* iConfiguration */
    0xC0,                                 /* bmAttributes: Self Powered */
    0x32,                                 /* MaxPower = 100 mA */

    /* Interface 0: Audio Control */
    AUDIO_INTERFACE_DESC_SIZE,            /* bLength */
    USB_DESC_TYPE_INTERFACE,              /* bDescriptorType */
    0x00,                                 /* bInterfaceNumber */
    0x00,                                 /* bAlternateSetting */
    0x00,                                 /* bNumEndpoints */
    USB_DEVICE_CLASS_AUDIO,               /* bInterfaceClass */
    AUDIO_SUBCLASS_AUDIOCONTROL,          /* bInterfaceSubClass */
    AUDIO_PROTOCOL_UNDEFINED,             /* bInterfaceProtocol */
    0x00,                                 /* iInterface */

    /* Audio Control Interface Header Descriptor */
    0x0A,                                 /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_CONTROL_HEADER,                 /* bDescriptorSubtype */
    0x00, 0x01,                           /* bcdADC = 1.00 */
    0x64, 0x00,                           /* wTotalLength = 100 bytes */
    0x02,                                 /* bInCollection = 2 streaming interfaces */
    0x01,                                 /* baInterfaceNr(1) = Interface 1 belongs to AC */
    0x02,                                 /* baInterfaceNr(2) = Interface 2 belongs to AC */

    /* Audio Control Input Terminal Descriptor (Microphone) */
    AUDIO_INPUT_TERMINAL_DESC_SIZE,       /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_CONTROL_INPUT_TERMINAL,         /* bDescriptorSubtype */
    0x01,                                 /* bTerminalID */
    0x01, 0x02,                           /* wTerminalType = Microphone */
    0x00,                                 /* bAssocTerminal */
    0x01,                                 /* bNrChannels = 1 channel */
    0x00, 0x00,                           /* wChannelConfig = Mono */
    0x00,                                 /* iChannelNames */
    0x00,                                 /* iTerminal */

    /* Audio Control Feature Unit Descriptor (Input Volume/Mute) */
    0x0A,                                 /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_CONTROL_FEATURE_UNIT,           /* bDescriptorSubtype */
    0x02,                                 /* bUnitID */
    0x01,                                 /* bSourceID = Input Terminal 1 */
    0x01,                                 /* bControlSize = 1 byte per control */
    0x03,                                 /* bmaControls(0) = Mute + Volume for master */
    0x00,                                 /* bmaControls(1) = Nothing for channel 1 */
    0x00,                                 /* iFeature */

    /* Audio Control Output Terminal Descriptor (USB OUT) */
    AUDIO_OUTPUT_TERMINAL_DESC_SIZE,      /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_CONTROL_OUTPUT_TERMINAL,        /* bDescriptorSubtype */
    0x03,                                 /* bTerminalID */
    0x01, 0x01,                           /* wTerminalType = USB Streaming */
    0x00,                                 /* bAssocTerminal */
    0x02,                                 /* bSourceID = Feature Unit 2 */
    0x00,                                 /* iTerminal */

    /* Audio Control Input Terminal Descriptor (USB IN) */
    AUDIO_INPUT_TERMINAL_DESC_SIZE,       /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_CONTROL_INPUT_TERMINAL,         /* bDescriptorSubtype */
    0x04,                                 /* bTerminalID */
    0x01, 0x01,                           /* wTerminalType = USB Streaming */
    0x00,                                 /* bAssocTerminal */
    0x02,                                 /* bNrChannels = 2 channels */
    0x03, 0x00,                           /* wChannelConfig = Left + Right Front */
    0x00,                                 /* iChannelNames */
    0x00,                                 /* iTerminal */

    /* Audio Control Feature Unit Descriptor (Output Volume/Mute) */
    0x0B,                                 /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_CONTROL_FEATURE_UNIT,           /* bDescriptorSubtype */
    0x05,                                 /* bUnitID */
    0x04,                                 /* bSourceID = Input Terminal 4 */
    0x01,                                 /* bControlSize = 1 byte per control */
    0x03,                                 /* bmaControls(0) = Mute + Volume for master */
    0x00,                                 /* bmaControls(1) = Nothing for left channel */
    0x00,                                 /* bmaControls(2) = Nothing for right channel */
    0x00,                                 /* iFeature */

    /* Audio Control Output Terminal Descriptor (Speakers) */
    AUDIO_OUTPUT_TERMINAL_DESC_SIZE,      /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_CONTROL_OUTPUT_TERMINAL,        /* bDescriptorSubtype */
    0x06,                                 /* bTerminalID */
    0x01, 0x03,                           /* wTerminalType = Speaker */
    0x00,                                 /* bAssocTerminal */
    0x05,                                 /* bSourceID = Feature Unit 5 */
    0x00,                                 /* iTerminal */

    /* Interface 1: Audio Streaming (Input - Microphone to USB) */
    AUDIO_INTERFACE_DESC_SIZE,            /* bLength */
    USB_DESC_TYPE_INTERFACE,              /* bDescriptorType */
    0x01,                                 /* bInterfaceNumber */
    0x00,                                 /* bAlternateSetting */
    0x00,                                 /* bNumEndpoints */
    USB_DEVICE_CLASS_AUDIO,               /* bInterfaceClass */
    AUDIO_SUBCLASS_AUDIOSTREAMING,        /* bInterfaceSubClass */
    AUDIO_PROTOCOL_UNDEFINED,             /* bInterfaceProtocol */
    0x00,                                 /* iInterface */

    /* Interface 1, Alternate Setting 1 */
    AUDIO_INTERFACE_DESC_SIZE,            /* bLength */
    USB_DESC_TYPE_INTERFACE,              /* bDescriptorType */
    0x01,                                 /* bInterfaceNumber */
    0x01,                                 /* bAlternateSetting */
    0x01,                                 /* bNumEndpoints */
    USB_DEVICE_CLASS_AUDIO,               /* bInterfaceClass */
    AUDIO_SUBCLASS_AUDIOSTREAMING,        /* bInterfaceSubClass */
    AUDIO_PROTOCOL_UNDEFINED,             /* bInterfaceProtocol */
    0x00,                                 /* iInterface */

    /* Audio Streaming Interface Descriptor */
    AUDIO_STREAMING_INTERFACE_DESC_SIZE,  /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_STREAMING_GENERAL,              /* bDescriptorSubtype */
    0x03,                                 /* bTerminalLink = Output Terminal 3 */
    0x01,                                 /* bDelay */
    0x01, 0x00,                           /* wFormatTag = PCM */

    /* Audio Type I Format Descriptor */
    0x0B,                                 /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_STREAMING_FORMAT_TYPE,          /* bDescriptorSubtype */
    AUDIO_FORMAT_TYPE_I,                  /* bFormatType */
    0x01,                                 /* bNrChannels = 1 channel */
    0x02,                                 /* bSubFrameSize = 2 bytes */
    0x10,                                 /* bBitResolution = 16 bits */
    0x01,                                 /* bSamFreqType = 1 sampling frequency */
    SAMPLE_FREQ(USBD_AUDIO_FREQ),         /* tSamFreq = 48000 Hz */

    /* Endpoint 1 - Audio Data IN */
    AUDIO_STANDARD_ENDPOINT_DESC_SIZE,    /* bLength */
    USB_DESC_TYPE_ENDPOINT,               /* bDescriptorType */
    AUDIO_IN_EP,                          /* bEndpointAddress = IN endpoint 1 */
    USBD_EP_TYPE_ISOC,                    /* bmAttributes = Isochronous */
    AUDIO_PACKET_SZE(USBD_AUDIO_FREQ, 1), /* wMaxPacketSize */
    0x01,                                 /* bInterval */
    0x00,                                 /* bRefresh */
    0x00,                                 /* bSynchAddress */

    /* Endpoint - Audio Streaming Descriptor */
    AUDIO_STREAMING_ENDPOINT_DESC_SIZE,   /* bLength */
    AUDIO_ENDPOINT_DESC_TYPE,             /* bDescriptorType */
    AUDIO_ENDPOINT_GENERAL,               /* bDescriptorSubtype */
    0x00,                                 /* bmAttributes */
    0x00,                                 /* bLockDelayUnits */
    0x00, 0x00,                           /* wLockDelay */

    /* Interface 2: Audio Streaming (Output - USB to Speakers) */
    AUDIO_INTERFACE_DESC_SIZE,            /* bLength */
    USB_DESC_TYPE_INTERFACE,              /* bDescriptorType */
    0x02,                                 /* bInterfaceNumber */
    0x00,                                 /* bAlternateSetting */
    0x00,                                 /* bNumEndpoints */
    USB_DEVICE_CLASS_AUDIO,               /* bInterfaceClass */
    AUDIO_SUBCLASS_AUDIOSTREAMING,        /* bInterfaceSubClass */
    AUDIO_PROTOCOL_UNDEFINED,             /* bInterfaceProtocol */
    0x00,                                 /* iInterface */

    /* Interface 2, Alternate Setting 1 */
    AUDIO_INTERFACE_DESC_SIZE,            /* bLength */
    USB_DESC_TYPE_INTERFACE,              /* bDescriptorType */
    0x02,                                 /* bInterfaceNumber */
    0x01,                                 /* bAlternateSetting */
    0x01,                                 /* bNumEndpoints */
    USB_DEVICE_CLASS_AUDIO,               /* bInterfaceClass */
    AUDIO_SUBCLASS_AUDIOSTREAMING,        /* bInterfaceSubClass */
    AUDIO_PROTOCOL_UNDEFINED,             /* bInterfaceProtocol */
    0x00,                                 /* iInterface */

    /* Audio Streaming Interface Descriptor */
    AUDIO_STREAMING_INTERFACE_DESC_SIZE,  /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_STREAMING_GENERAL,              /* bDescriptorSubtype */
    0x04,                                 /* bTerminalLink = Input Terminal 4 */
    0x01,                                 /* bDelay */
    0x01, 0x00,                           /* wFormatTag = PCM */

    /* Audio Type I Format Descriptor */
    0x0B,                                 /* bLength */
    AUDIO_INTERFACE_DESC_TYPE,            /* bDescriptorType */
    AUDIO_STREAMING_FORMAT_TYPE,          /* bDescriptorSubtype */
    AUDIO_FORMAT_TYPE_I,                  /* bFormatType */
    0x02,                                 /* bNrChannels = 2 channels */
    0x02,                                 /* bSubFrameSize = 2 bytes */
    0x10,                                 /* bBitResolution = 16 bits */
    0x01,                                 /* bSamFreqType = 1 sampling frequency */
    SAMPLE_FREQ(USBD_AUDIO_FREQ),         /* tSamFreq = 48000 Hz */

    /* Endpoint 2 - Audio Data OUT */
    AUDIO_STANDARD_ENDPOINT_DESC_SIZE,    /* bLength */
    USB_DESC_TYPE_ENDPOINT,               /* bDescriptorType */
    AUDIO_OUT_EP,                         /* bEndpointAddress = OUT endpoint 2 */
    USBD_EP_TYPE_ISOC,                    /* bmAttributes = Isochronous */
    AUDIO_PACKET_SZE(USBD_AUDIO_FREQ, 2), /* wMaxPacketSize */
    0x01,                                 /* bInterval */
    0x00,                                 /* bRefresh */
    0x00,                                 /* bSynchAddress */

    /* Endpoint - Audio Streaming Descriptor */
    AUDIO_STREAMING_ENDPOINT_DESC_SIZE,   /* bLength */
    AUDIO_ENDPOINT_DESC_TYPE,             /* bDescriptorType */
    AUDIO_ENDPOINT_GENERAL,               /* bDescriptorSubtype */
    0x00,                                 /* bmAttributes */
    0x00,                                 /* bLockDelayUnits */
    0x00, 0x00,                           /* wLockDelay */
};

/* USB String Descriptors */
__ALIGN_BEGIN uint8_t USBD_LangIDDesc[USB_LEN_LANGID_STR_DESC] __ALIGN_END = {
    USB_LEN_LANGID_STR_DESC,
    USB_DESC_TYPE_STRING,
    LOBYTE(USBD_LANGID_STRING),
    HIBYTE(USBD_LANGID_STRING),
};

__ALIGN_BEGIN uint8_t USBD_StrDesc[USBD_MAX_STR_DESC_SIZ] __ALIGN_END;

/* Private function prototypes */
static void Get_SerialNum(void);
static void IntToUnicode(uint32_t value, uint8_t* pbuf, uint8_t len);

/* USB Device Descriptor Functions */
uint8_t* USBD_AUDIO_DeviceDescriptor(USBD_SpeedTypeDef speed, uint16_t* length)
{
    UNUSED(speed);
    *length = sizeof(USBD_AUDIO_DeviceDesc);
    return USBD_AUDIO_DeviceDesc;
}

uint8_t* USBD_AUDIO_LangIDStrDescriptor(USBD_SpeedTypeDef speed, uint16_t* length)
{
    UNUSED(speed);
    *length = sizeof(USBD_LangIDDesc);
    return USBD_LangIDDesc;
}

uint8_t* USBD_AUDIO_ProductStrDescriptor(USBD_SpeedTypeDef speed, uint16_t* length)
{
    UNUSED(speed);
    USBD_GetString((uint8_t*)USBD_PRODUCT_STRING, USBD_StrDesc, length);
    return USBD_StrDesc;
}

uint8_t* USBD_AUDIO_ManufacturerStrDescriptor(USBD_SpeedTypeDef speed, uint16_t* length)
{
    UNUSED(speed);
    USBD_GetString((uint8_t*)USBD_MANUFACTURER_STRING, USBD_StrDesc, length);
    return USBD_StrDesc;
}

uint8_t* USBD_AUDIO_SerialStrDescriptor(USBD_SpeedTypeDef speed, uint16_t* length)
{
    UNUSED(speed);
    *length = USB_SIZ_STRING_SERIAL;
    Get_SerialNum();
    return USBD_StrDesc;
}

uint8_t* USBD_AUDIO_ConfigStrDescriptor(USBD_SpeedTypeDef speed, uint16_t* length)
{
    UNUSED(speed);
    USBD_GetString((uint8_t*)USBD_CONFIGURATION_STRING, USBD_StrDesc, length);
    return USBD_StrDesc;
}

uint8_t* USBD_AUDIO_InterfaceStrDescriptor(USBD_SpeedTypeDef speed, uint16_t* length)
{
    UNUSED(speed);
    USBD_GetString((uint8_t*)USBD_INTERFACE_STRING, USBD_StrDesc, length);
    return USBD_StrDesc;
}

/* USB Descriptor Structure */
USBD_DescriptorsTypeDef AUDIO_Desc = {
    USBD_AUDIO_DeviceDescriptor,
    USBD_AUDIO_LangIDStrDescriptor,
    USBD_AUDIO_ManufacturerStrDescriptor,
    USBD_AUDIO_ProductStrDescriptor,
    USBD_AUDIO_SerialStrDescriptor,
    USBD_AUDIO_ConfigStrDescriptor,
    USBD_AUDIO_InterfaceStrDescriptor,
};

/* Private functions */
static void Get_SerialNum(void)
{
    uint32_t deviceserial0, deviceserial1, deviceserial2;
    
    deviceserial0 = *(uint32_t*)DEVICE_ID1;
    deviceserial1 = *(uint32_t*)DEVICE_ID2;
    deviceserial2 = *(uint32_t*)DEVICE_ID3;
    
    deviceserial0 += deviceserial2;
    
    if (deviceserial0 != 0) {
        IntToUnicode(deviceserial0, &USBD_StrDesc[2], 8);
        IntToUnicode(deviceserial1, &USBD_StrDesc[18], 4);
    }
}

static void IntToUnicode(uint32_t value, uint8_t* pbuf, uint8_t len)
{
    uint8_t idx = 0;
    
    for (idx = 0; idx < len; idx++) {
        if (((value >> 28)) < 0xA) {
            pbuf[2 * idx] = (value >> 28) + '0';
        } else {
            pbuf[2 * idx] = (value >> 28) + 'A' - 10;
        }
        
        value = value << 4;
        pbuf[2 * idx + 1] = 0;
    }
}

/* Helper Macros for Descriptor */
#define SAMPLE_FREQ(frq)      (uint8_t)(frq), (uint8_t)((frq >> 8)), (uint8_t)((frq >> 16))
#define AUDIO_PACKET_SZE(frq, ch) (uint8_t)(((frq * 2 * ch)/1000) & 0xFF), \
                                   (uint8_t)((((frq * 2 * ch)/1000) >> 8) & 0xFF)

/* Endpoint Addresses */
#define AUDIO_OUT_EP           0x01
#define AUDIO_IN_EP            0x81

/* Descriptor Type and Size Definitions */
#define AUDIO_INTERFACE_DESC_TYPE    0x24
#define AUDIO_ENDPOINT_DESC_TYPE     0x25
#define USB_AUDIO_CONFIG_DESC_SIZ    (USB_LEN_CFG_DESC + AUDIO_INTERFACE_DESC_SIZE + \
                                     AUDIO_CONTROL_INTERFACE_DESC_SIZ + \
                                     AUDIO_STREAMING_INTERFACE_DESC_SIZE * 2 + \
                                     AUDIO_OUT_STREAMING_ENDPOINT_DESC_SIZE + \
                                     AUDIO_IN_STREAMING_ENDPOINT_DESC_SIZE)

#define AUDIO_CONTROL_INTERFACE_DESC_SIZ  (AUDIO_INTERFACE_DESC_SIZE + \
                                          AUDIO_CONTROL_HEADER_DESC_SIZ + \
                                          AUDIO_INPUT_TERMINAL_DESC_SIZE * 2 + \
                                          AUDIO_OUTPUT_TERMINAL_DESC_SIZE * 2 + \
                                          AUDIO_FEATURE_UNIT_DESC_SIZ * 2)

#define AUDIO_CONTROL_HEADER_DESC_SIZ     0x0A
#define AUDIO_FEATURE_UNIT_DESC_SIZ       0x0A
