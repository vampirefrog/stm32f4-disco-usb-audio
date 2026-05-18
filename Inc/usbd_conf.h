/* USB Device Library configuration. The Library reads these macros at
 * compile time to size endpoint FIFOs, packet buffers, descriptor tables.
 */

#ifndef USBD_CONF_H
#define USBD_CONF_H

#include "stm32f4xx_hal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define USBD_MAX_NUM_INTERFACES         3U   /* AC + AS-out + AS-in */
#define USBD_MAX_NUM_CONFIGURATION      1U
#define USBD_MAX_STR_DESC_SIZ           512U
#define USBD_SUPPORT_USER_STRING_DESC   1U
#define USBD_SELF_POWERED               0U
#define USBD_DEBUG_LEVEL                0U

#define USBD_LPM_ENABLED                0U

#define USBD_malloc                     malloc
#define USBD_free                       free
#define USBD_memset                     memset
#define USBD_memcpy                     memcpy
#define USBD_Delay                      HAL_Delay

/* Indices for string descriptors -- referenced by usbd_desc.c */
#ifndef USBD_IDX_LANGID_STR
#define USBD_IDX_LANGID_STR             0x00U
#define USBD_IDX_MFC_STR                0x01U
#define USBD_IDX_PRODUCT_STR            0x02U
#define USBD_IDX_SERIAL_STR             0x03U
#define USBD_IDX_CONFIG_STR             0x04U
#define USBD_IDX_INTERFACE_STR          0x05U
#endif

#if (USBD_DEBUG_LEVEL > 0U)
#define USBD_UsrLog(...)   do { printf(__VA_ARGS__); printf("\n"); } while (0)
#else
#define USBD_UsrLog(...)   do { } while (0)
#endif
#define USBD_ErrLog(...)   do { } while (0)
#define USBD_DbgLog(...)   do { } while (0)

#endif /* USBD_CONF_H */
