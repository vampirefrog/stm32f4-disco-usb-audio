/*
 * USB Device Descriptors Header File
 * usbd_desc.h
 */

#ifndef __USBD_DESC_H
#define __USBD_DESC_H

#ifdef __cplusplus
extern "C" {
#endif

#include "usbd_def.h"

/* Device and Configuration Descriptor sizes */
#define USB_SIZ_DEVICE_DESC                     18
#define USB_SIZ_STRING_LANGID                   4
#define USB_SIZ_STRING_SERIAL                   26

/* Descriptor indices */
#define USBD_IDX_LANGID_STR                     0x00
#define USBD_IDX_MFC_STR                        0x01
#define USBD_IDX_PRODUCT_STR                    0x02
#define USBD_IDX_SERIAL_STR                     0x03
#define USBD_IDX_CONFIG_STR                     0x04
#define USBD_IDX_INTERFACE_STR                  0x05

/* USB Device unique ID registers */
#define DEVICE_ID1                              (UID_BASE)
#define DEVICE_ID2                              (UID_BASE + 0x4)
#define DEVICE_ID3                              (UID_BASE + 0x8)

/* External descriptor structure */
extern USBD_DescriptorsTypeDef AUDIO_Desc;

#ifdef __cplusplus
}
#endif

#endif /* __USBD_DESC_H */

/*
 * USB Audio Descriptor Definitions
 * usbd_audio_desc.h 
 */

#ifndef __USBD_AUDIO_DESC_H
#define __USBD_AUDIO_DESC_H

#ifdef __cplusplus
extern "C" {
#endif

/* Audio Class Codes */
#define USB_DEVICE_CLASS_AUDIO                  0x01
#define AUDIO_SUBCLASS_AUDIOCONTROL             0x01
#define AUDIO_SUBCLASS_AUDIOSTREAMING           0x02
#define AUDIO_PROTOCOL_UNDEFINED                0x00

/* Audio Control Interface Descriptor Subtypes */
#define AUDIO_CONTROL_HEADER                    0x01
#define AUDIO_CONTROL_INPUT_TERMINAL            0x02
#define AUDIO_CONTROL_OUTPUT_TERMINAL           0x03
#define AUDIO_CONTROL_MIXER_UNIT                0x04
#define AUDIO_CONTROL_SELECTOR_UNIT             0x05
#define AUDIO_CONTROL_FEATURE_UNIT              0x06
#define AUDIO_CONTROL_PROCESSING_UNIT           0x07
#define AUDIO_CONTROL_EXTENSION_UNIT            0x08

/* Audio Streaming Interface Descriptor Subtypes */
#define AUDIO_STREAMING_GENERAL                 0x01
#define AUDIO_STREAMING_FORMAT_TYPE             0x02

/* Audio Data Endpoint Descriptor Subtypes */
#define AUDIO_ENDPOINT_GENERAL                  0x01

/* Audio Format Type Codes */
#define AUDIO_FORMAT_TYPE_I                     0x01
#define AUDIO_FORMAT_TYPE_II                    0x02
#define AUDIO_FORMAT_TYPE_III                   0x03

/* Audio Control Selectors */
#define AUDIO_CONTROL_UNDEFINED                 0x00
#define AUDIO_MUTE_CONTROL                      0x01
#define AUDIO_VOLUME_CONTROL                    0x02
#define AUDIO_BASS_CONTROL                      0x03
#define AUDIO_MID_CONTROL                       0x04
#define AUDIO_TREBLE_CONTROL                    0x05

/* Terminal Types */
#define AUDIO_TERMINAL_TYPE_USB_UNDEFINED       0x0100
#define AUDIO_TERMINAL_TYPE_USB_STREAMING       0x0101
#define AUDIO_TERMINAL_TYPE_USB_VENDOR_SPEC     0x01FF

/* Input Terminal Types */
#define AUDIO_TERMINAL_TYPE_INPUT_UNDEFINED     0x0200
#define AUDIO_TERMINAL_TYPE_INPUT_MICROPHONE    0x0201
#define AUDIO_TERMINAL_TYPE_INPUT_DESKTOP_MIC   0x0202
#define AUDIO_TERMINAL_TYPE_INPUT_PERSONAL_MIC  0x0203

/* Output Terminal Types */
#define AUDIO_TERMINAL_TYPE_OUTPUT_UNDEFINED    0x0300
#define AUDIO_TERMINAL_TYPE_OUTPUT_SPEAKER      0x0301
#define AUDIO_TERMINAL_TYPE_OUTPUT_HEADPHONES   0x0302
#define AUDIO_TERMINAL_TYPE_OUTPUT_HEAD_MOUNTED 0x0303
#define AUDIO_TERMINAL_TYPE_OUTPUT_DESKTOP      0x0304

/* Audio Endpoint Types */
#define USB_ENDPOINT_TYPE_ISOCHRONOUS           0x01
#define USB_ENDPOINT_SYNC_NONE                  0x00
#define USB_ENDPOINT_SYNC_ASYNCHRONOUS          0x04
#define USB_ENDPOINT_SYNC_ADAPTIVE              0x08
#define USB_ENDPOINT_SYNC_SYNCHRONOUS           0x0C

/* Audio specific endpoint attributes */
#define AUDIO_EP_CONTROL_UNDEFINED              0x00
#define AUDIO_SAMPLING_FREQ_CONTROL             0x01
#define AUDIO_PITCH_CONTROL                     0x02

/* Audio Configuration Constants */
#define USBD_AUDIO_FREQ                         48000U
#define USBD_AUDIO_INPUT_CHANNELS               1U
#define USBD_AUDIO_OUTPUT_CHANNELS              2U
#define USBD_AUDIO_SAMPLE_SIZE                  16U

/* Packet Size Calculations */
#define AUDIO_SAMPLE_FREQ(frq)                  (uint8_t)(frq), (uint8_t)((frq >> 8)), (uint8_t)((frq >> 16))
#define AUDIO_PACKET_SZE(frq, ch)               (uint8_t)(((frq * 2 * ch)/1000) & 0xFF), \
                                               (uint8_t)((((frq * 2 * ch)/1000) >> 8) & 0xFF)

/* Endpoint addresses */
#define AUDIO_OUT_EP                            0x01
#define AUDIO_IN_EP                             0x81

/* Descriptor lengths */
#define AUDIO_INTERFACE_DESC_SIZE               9
#define AUDIO_CONTROL_HEADER_DESC_SIZE          10
#define AUDIO_INPUT_TERMINAL_DESC_SIZE          12
#define AUDIO_OUTPUT_TERMINAL_DESC_SIZE         9
#define AUDIO_FEATURE_UNIT_DESC_SIZE(ch)        (7 + ch)
#define AUDIO_STREAMING_INTERFACE_DESC_SIZE     7
#define AUDIO_FORMAT_TYPE_DESC_SIZE             11
#define AUDIO_STANDARD_ENDPOINT_DESC_SIZE       9
#define AUDIO_STREAMING_ENDPOINT_DESC_SIZE      7

/* Total Configuration Descriptor Size */
#define USB_AUDIO_CONFIG_DESC_SIZ               (9 + /* Configuration */ \
                                                9 + /* AC Interface */ \
                                                10 + /* AC Header */ \
                                                12 + /* Input Terminal (Mic) */ \
                                                10 + /* Feature Unit (Mic) */ \
                                                9 + /* Output Terminal (USB) */ \
                                                12 + /* Input Terminal (USB) */ \
                                                11 + /* Feature Unit (Speaker) */ \
                                                9 + /* Output Terminal (Speaker) */ \
                                                9 + /* AS Interface 1 (Alt 0) */ \
                                                9 + /* AS Interface 1 (Alt 1) */ \
                                                7 + /* AS General */ \
                                                11 + /* Format Type */ \
                                                9 + /* Endpoint */ \
                                                7 + /* AS Endpoint */ \
                                                9 + /* AS Interface 2 (Alt 0) */ \
                                                9 + /* AS Interface 2 (Alt 1) */ \
                                                7 + /* AS General */ \
                                                11 + /* Format Type */ \
                                                9 + /* Endpoint */ \
                                                7)  /* AS Endpoint */

#ifdef __cplusplus
}
#endif

#endif /* __USBD_AUDIO_DESC_H */

/*
 * USB Configuration Header 
 * usbd_conf.h - Add these definitions to your existing usbd_conf.h
 */

#ifndef __USBD_CONF_ADDITIONS_H
#define __USBD_CONF_ADDITIONS_H

/* Audio Class specific defines */
#define USBD_AUDIO_CLASS                        1

/* Audio endpoints */
#define AUDIO_OUT_EP                            0x01
#define AUDIO_IN_EP                             0x81

/* Audio buffer sizes */
#define AUDIO_OUT_PACKET                        (uint32_t)(((USBD_AUDIO_FREQ * 2 * 2) / 1000))
#define AUDIO_IN_PACKET                         (uint32_t)(((USBD_AUDIO_FREQ * 2 * 1) / 1000))

/* Audio Commands */
#define AUDIO_REQ_GET_CUR                       0x81
#define AUDIO_REQ_GET_MIN                       0x82
#define AUDIO_REQ_GET_MAX                       0x83
#define AUDIO_REQ_GET_RES                       0x84
#define AUDIO_REQ_SET_CUR                       0x01
#define AUDIO_REQ_SET_MIN                       0x02
#define AUDIO_REQ_SET_MAX                       0x03
#define AUDIO_REQ_SET_RES                       0x04

/* Audio Controls */
#define VOLUME_CONTROL                          0x02
#define MUTE_CONTROL                           0x01

/* Feature Unit IDs (must match descriptor) */
#define AUDIO_INPUT_FEATURE_UNIT_ID             0x02
#define AUDIO_OUTPUT_FEATURE_UNIT_ID            0x05

/* Terminal IDs (must match descriptor) */
#define AUDIO_INPUT_TERMINAL_MIC_ID             0x01
#define AUDIO_OUTPUT_TERMINAL_USB_ID            0x03
#define AUDIO_INPUT_TERMINAL_USB_ID             0x04
#define AUDIO_OUTPUT_TERMINAL_SPEAKER_ID        0x06

#endif /* __USBD_CONF_ADDITIONS_H */
