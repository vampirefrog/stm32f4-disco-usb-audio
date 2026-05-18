/* USB Audio Class 1.0 device: speaker (OUT) + microphone (IN).
 *
 * Three interfaces:
 *   IF 0  AudioControl
 *   IF 1  AudioStreaming: speaker     -- alt 0 idle, alt 1 active
 *   IF 2  AudioStreaming: microphone  -- alt 0 idle, alt 1 active
 *
 * Endpoints (selected by alt 1):
 *   EP 0x01 OUT  speaker data        isoc, sync attr depends on USB_SYNC_MODE
 *   EP 0x81 IN   feedback (3 B)      isoc, ASYNC mode only
 *   EP 0x82 IN   mic data            isoc, async
 *
 * Multi-rate playback is exposed via Format Type I descriptor (8 discrete
 * sample rates). Host switches rate via SET_CUR sampling frequency on the
 * speaker OUT endpoint; we call audio_on_rate_changed() to reconfigure
 * PLLI2S + CS43L22 in audio_sync.c / cs43l22.c.
 */

#include "usbd_audio.h"
#include "usbd_desc.h"
#include "usbd_ctlreq.h"
#include "audio_config.h"
#include <string.h>

#define AUDIO_AC_INTERFACE      0
#define AUDIO_AS_INTERFACE_SPK  1
#define AUDIO_AS_INTERFACE_MIC  2

/* OUT endpoint sync attribute byte */
#if USB_SYNC_MODE == USB_SYNC_ASYNC
#define AUDIO_OUT_EP_SYNC       0x05   /* isoc + async + data       */
#define AUDIO_HAS_FEEDBACK_EP   1
#elif USB_SYNC_MODE == USB_SYNC_ADAPTIVE
#define AUDIO_OUT_EP_SYNC       0x09   /* isoc + adaptive + data    */
#define AUDIO_HAS_FEEDBACK_EP   0
#elif USB_SYNC_MODE == USB_SYNC_SYNCHRONOUS
#define AUDIO_OUT_EP_SYNC       0x0D   /* isoc + sync + data        */
#define AUDIO_HAS_FEEDBACK_EP   0
#else
#error "USB_SYNC_MODE must be one of USB_SYNC_ASYNC / ADAPTIVE / SYNCHRONOUS"
#endif

#define AUDIO_IN_EP_SYNC        0x05   /* mic always async-from-host's perspective */

/* -------------------------------------------------------------------------
 * Static state
 * ------------------------------------------------------------------------- */
typedef struct {
    uint8_t  spk_alt;
    uint8_t  mic_alt;

    /* Mute/volume (stored only -- could route to CS43L22 later) */
    uint8_t  spk_mute;
    int16_t  spk_volume;   /* Q8.8 dB */
    uint8_t  mic_mute;
    int16_t  mic_volume;

    /* Setup state for SET_CUR class requests that carry data in DATA stage. */
    uint8_t  ctl_pending;       /* nonzero when waiting for ctl data        */
    uint8_t  ctl_request;       /* selector (mute=1, volume=2, samplefreq=1)*/
    uint8_t  ctl_entity;        /* entity ID for FU requests                */
    uint8_t  ctl_target;        /* 'F' = feature unit, 'E' = endpoint       */
    uint16_t ctl_endpoint;      /* if target = E                            */
    uint8_t  ctl_buf[8];
} audio_state_t;

static audio_state_t st;

/* Ring buffers actually live in main.c, declared in header. */
ringbuf_t audio_out_ring;
ringbuf_t audio_in_ring;
volatile uint32_t audio_out_freq         = AUDIO_OUT_FREQ_DEFAULT;
volatile uint32_t audio_fb_value_q10_14  = (AUDIO_OUT_FREQ_DEFAULT / 1000U) << 14;

/* Per-endpoint static transfer buffers. */
__ALIGN_BEGIN static uint8_t usb_out_buf[AUDIO_OUT_PACKET_SIZE_MAX] __ALIGN_END;
__ALIGN_BEGIN static uint8_t usb_in_buf [AUDIO_IN_PACKET_SIZE]      __ALIGN_END;
#if AUDIO_HAS_FEEDBACK_EP
__ALIGN_BEGIN static uint8_t usb_fb_buf [4]                         __ALIGN_END;  /* 3 used */
#endif

/* -------------------------------------------------------------------------
 * Configuration descriptor
 * ------------------------------------------------------------------------- */
#define AC_HEADER_LEN           (8 + 2)   /* header + bInCollection list (2 AS IFs) */
#define AC_IT_LEN               12
#define AC_OT_LEN               9
#define AC_FU_LEN(ch_plus_1)    (7 + (ch_plus_1) * 1)   /* 1-byte bmaControls each */

#define AS_GENERAL_LEN          7
#define AS_FORMAT_HDR_LEN       8
#define AS_FORMAT_FREQ_BYTES(n) ((n) * 3)
#define AS_STD_EP_LEN           9
#define AS_CS_EP_LEN            7

#define AS_SPK_LEN              (9 + AS_GENERAL_LEN + AS_FORMAT_HDR_LEN + AS_FORMAT_FREQ_BYTES(AUDIO_OUT_NUM_FREQS) + AS_STD_EP_LEN + AS_CS_EP_LEN)
#define AS_MIC_LEN              (9 + AS_GENERAL_LEN + AS_FORMAT_HDR_LEN + AS_FORMAT_FREQ_BYTES(1) + AS_STD_EP_LEN + AS_CS_EP_LEN)

#if AUDIO_HAS_FEEDBACK_EP
#define AS_SPK_LEN_TOTAL        (AS_SPK_LEN + AS_STD_EP_LEN)
#else
#define AS_SPK_LEN_TOTAL        (AS_SPK_LEN)
#endif

#define AC_TOTAL_LEN            (9 + AC_HEADER_LEN + AC_IT_LEN + AC_FU_LEN(2) + AC_OT_LEN + AC_IT_LEN + AC_FU_LEN(3) + AC_OT_LEN)

#define CFG_TOTAL_LEN           (9 + AC_TOTAL_LEN + 9 + AS_SPK_LEN_TOTAL + 9 + AS_MIC_LEN)

/* The bmAttributes byte values for the speaker data EP differ by sync mode.
 * Macros are evaluated at compile time so the array below is a constant. */

__ALIGN_BEGIN static uint8_t USBD_AUDIO_CfgDesc[CFG_TOTAL_LEN] __ALIGN_END = {
    /* ----- Configuration descriptor ----- */
    0x09, USB_DESC_TYPE_CONFIGURATION,
    LOBYTE(CFG_TOTAL_LEN), HIBYTE(CFG_TOTAL_LEN),
    0x03,                       /* bNumInterfaces */
    0x01,                       /* bConfigurationValue */
    0x00,                       /* iConfiguration */
    0xC0,                       /* bmAttributes: self-powered */
    0x32,                       /* bMaxPower: 100 mA */

    /* ----- Standard AC interface (IF 0) ----- */
    0x09, USB_DESC_TYPE_INTERFACE,
    AUDIO_AC_INTERFACE, 0x00,
    0x00,                       /* bNumEndpoints */
    0x01, 0x01, 0x00,           /* Audio / Control / Protocol=0 */
    0x00,

    /* ----- Class-specific AC interface header ----- */
    AC_HEADER_LEN, 0x24, 0x01,  /* CS_INTERFACE, HEADER */
    0x00, 0x01,                 /* bcdADC 1.00 */
    LOBYTE(AC_TOTAL_LEN - 9), HIBYTE(AC_TOTAL_LEN - 9),   /* wTotalLength of CS descs */
    0x02,                       /* bInCollection: 2 AS interfaces */
    AUDIO_AS_INTERFACE_SPK, AUDIO_AS_INTERFACE_MIC,

    /* ----- Input Terminal (mic) ----- */
    AC_IT_LEN, 0x24, 0x02,
    UAC_IT_MIC,                 /* bTerminalID */
    0x01, 0x02,                 /* wTerminalType = 0x0201 microphone */
    0x00,                       /* bAssocTerminal */
    AUDIO_IN_CHANNELS,          /* bNrChannels = 1 */
    0x00, 0x00,                 /* wChannelConfig (none) */
    0x00, 0x00,                 /* iChannelNames, iTerminal */

    /* ----- Feature Unit (mic) ----- */
    AC_FU_LEN(2), 0x24, 0x06,
    UAC_FU_MIC,                 /* bUnitID */
    UAC_IT_MIC,                 /* bSourceID */
    0x01,                       /* bControlSize = 1 */
    0x03,                       /* bmaControls(0) master: mute|volume */
    0x00,                       /* bmaControls(1) ch1: none */
    0x00,                       /* iFeature */

    /* ----- Output Terminal (USB IN streaming) ----- */
    AC_OT_LEN, 0x24, 0x03,
    UAC_OT_USB,                 /* bTerminalID */
    0x01, 0x01,                 /* wTerminalType = 0x0101 USB streaming */
    0x00,                       /* bAssocTerminal */
    UAC_FU_MIC,                 /* bSourceID */
    0x00,                       /* iTerminal */

    /* ----- Input Terminal (USB OUT streaming) ----- */
    AC_IT_LEN, 0x24, 0x02,
    UAC_IT_USB,                 /* bTerminalID */
    0x01, 0x01,                 /* wTerminalType = 0x0101 USB streaming */
    0x00,
    AUDIO_OUT_CHANNELS,         /* 2 channels */
    0x03, 0x00,                 /* wChannelConfig: L|R */
    0x00, 0x00,

    /* ----- Feature Unit (speaker) ----- */
    AC_FU_LEN(3), 0x24, 0x06,
    UAC_FU_SPK,
    UAC_IT_USB,
    0x01,                       /* bControlSize */
    0x03,                       /* master: mute|volume */
    0x00,                       /* ch1 */
    0x00,                       /* ch2 */
    0x00,                       /* iFeature */

    /* ----- Output Terminal (headphones) ----- */
    AC_OT_LEN, 0x24, 0x03,
    UAC_OT_SPK,
    0x02, 0x03,                 /* wTerminalType = 0x0302 headphones */
    0x00,
    UAC_FU_SPK,
    0x00,

    /* ===================================================================
     * AS interface for speaker (IF 1)
     * =================================================================== */
    /* Alt 0: zero bandwidth */
    0x09, USB_DESC_TYPE_INTERFACE,
    AUDIO_AS_INTERFACE_SPK, 0x00, 0x00,
    0x01, 0x02, 0x00, USBD_IDX_STR_AS_SPK,

    /* Alt 1: streaming */
    0x09, USB_DESC_TYPE_INTERFACE,
    AUDIO_AS_INTERFACE_SPK, 0x01,
#if AUDIO_HAS_FEEDBACK_EP
    0x02,                       /* bNumEndpoints = OUT data + IN feedback */
#else
    0x01,                       /* bNumEndpoints = OUT data only           */
#endif
    0x01, 0x02, 0x00, USBD_IDX_STR_AS_SPK,

    /* CS AS general */
    AS_GENERAL_LEN, 0x24, 0x01,
    UAC_IT_USB,                 /* bTerminalLink */
    0x01,                       /* bDelay: 1 frame */
    0x01, 0x00,                 /* wFormatTag = PCM */

    /* CS AS Format Type I */
    AS_FORMAT_HDR_LEN + AS_FORMAT_FREQ_BYTES(AUDIO_OUT_NUM_FREQS), 0x24, 0x02,
    0x01,                       /* bFormatType = I */
    AUDIO_OUT_CHANNELS,         /* bNrChannels */
    AUDIO_OUT_BIT_DEPTH / 8,    /* bSubFrameSize */
    AUDIO_OUT_BIT_DEPTH,        /* bBitResolution */
    AUDIO_OUT_NUM_FREQS,        /* bSamFreqType */
    /* SamFreq[1..8] -- UAC1 stores rates as 24-bit little-endian.
     * Keep in sync with audio_out_freqs[] in audio_sync.c. */
#define F24(f)  (uint8_t)(f), (uint8_t)((f) >> 8), (uint8_t)((f) >> 16)
    F24( 8000),
    F24(16000),
    F24(22050),
    F24(32000),
    F24(44100),
    F24(48000),
    F24(88200),
    F24(96000),
#undef F24

    /* Standard isoc OUT endpoint for speaker data */
    AS_STD_EP_LEN, USB_DESC_TYPE_ENDPOINT,
    AUDIO_OUT_EP,
    AUDIO_OUT_EP_SYNC,                            /* sync varies with mode  */
    LOBYTE(AUDIO_OUT_PACKET_SIZE_MAX), HIBYTE(AUDIO_OUT_PACKET_SIZE_MAX),
    0x01,                       /* bInterval = 1 ms                        */
    0x00,                       /* bRefresh                                */
#if AUDIO_HAS_FEEDBACK_EP
    AUDIO_FB_EP,                /* bSynchAddress -> feedback EP            */
#else
    0x00,
#endif

    /* CS AS isoc data endpoint */
    AS_CS_EP_LEN, 0x25, 0x01,
    0x01,                       /* bmAttributes bit0 = Sampling Freq control */
    0x00,                       /* bLockDelayUnits */
    0x00, 0x00,

#if AUDIO_HAS_FEEDBACK_EP
    /* Standard isoc IN feedback endpoint */
    AS_STD_EP_LEN, USB_DESC_TYPE_ENDPOINT,
    AUDIO_FB_EP,
    0x11,                       /* isoc + async + feedback usage */
    0x03, 0x00,                 /* wMaxPacketSize = 3 */
    0x01,                       /* bInterval = 1 ms */
    0x05,                       /* bRefresh = 2^5 frames = 32 ms */
    0x00,
#endif

    /* ===================================================================
     * AS interface for microphone (IF 2)
     * =================================================================== */
    0x09, USB_DESC_TYPE_INTERFACE,
    AUDIO_AS_INTERFACE_MIC, 0x00, 0x00,
    0x01, 0x02, 0x00, USBD_IDX_STR_AS_MIC,

    0x09, USB_DESC_TYPE_INTERFACE,
    AUDIO_AS_INTERFACE_MIC, 0x01,
    0x01,
    0x01, 0x02, 0x00, USBD_IDX_STR_AS_MIC,

    AS_GENERAL_LEN, 0x24, 0x01,
    UAC_OT_USB,                 /* bTerminalLink */
    0x01,
    0x01, 0x00,

    AS_FORMAT_HDR_LEN + AS_FORMAT_FREQ_BYTES(1), 0x24, 0x02,
    0x01,
    AUDIO_IN_CHANNELS,
    AUDIO_IN_BIT_DEPTH / 8,
    AUDIO_IN_BIT_DEPTH,
    0x01,                       /* one discrete frequency: 16 kHz */
    LOBYTE(AUDIO_IN_FREQ), HIBYTE(AUDIO_IN_FREQ), 0x00,

    AS_STD_EP_LEN, USB_DESC_TYPE_ENDPOINT,
    AUDIO_IN_EP,
    AUDIO_IN_EP_SYNC,
    LOBYTE(AUDIO_IN_PACKET_SIZE), HIBYTE(AUDIO_IN_PACKET_SIZE),
    0x01,
    0x00,
    0x00,

    AS_CS_EP_LEN, 0x25, 0x01,
    0x00,                       /* no controls on mic EP */
    0x00,
    0x00, 0x00,
};

/* Device qualifier (HS dual-speed) -- we're FS only but the host may ask. */
__ALIGN_BEGIN static uint8_t USBD_AUDIO_DeviceQualifierDesc[USB_LEN_DEV_QUALIFIER_DESC] __ALIGN_END = {
    USB_LEN_DEV_QUALIFIER_DESC, USB_DESC_TYPE_DEVICE_QUALIFIER,
    0x00, 0x02, 0x00, 0x00, 0x00,
    0x40, 0x01, 0x00,
};

/* -------------------------------------------------------------------------
 * Class state machine
 * ------------------------------------------------------------------------- */
static uint8_t  USBD_AUDIO_Init        (USBD_HandleTypeDef *pdev, uint8_t cfgidx);
static uint8_t  USBD_AUDIO_DeInit      (USBD_HandleTypeDef *pdev, uint8_t cfgidx);
static uint8_t  USBD_AUDIO_Setup       (USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req);
static uint8_t *USBD_AUDIO_GetCfgDesc  (uint16_t *length);
static uint8_t *USBD_AUDIO_GetDeviceQualifierDesc(uint16_t *length);
static uint8_t  USBD_AUDIO_DataIn      (USBD_HandleTypeDef *pdev, uint8_t epnum);
static uint8_t  USBD_AUDIO_DataOut     (USBD_HandleTypeDef *pdev, uint8_t epnum);
static uint8_t  USBD_AUDIO_EP0_RxReady (USBD_HandleTypeDef *pdev);
static uint8_t  USBD_AUDIO_EP0_TxReady (USBD_HandleTypeDef *pdev);
static uint8_t  USBD_AUDIO_SOF         (USBD_HandleTypeDef *pdev);
static uint8_t  USBD_AUDIO_IsoINIncomplete (USBD_HandleTypeDef *pdev, uint8_t epnum);
static uint8_t  USBD_AUDIO_IsoOutIncomplete(USBD_HandleTypeDef *pdev, uint8_t epnum);

static uint8_t *USBD_AUDIO_GetUsrStrDescriptor(USBD_HandleTypeDef *pdev, uint8_t index, uint16_t *length)
{
    static __ALIGN_BEGIN uint8_t buf[64] __ALIGN_END;
    const char *s = NULL;
    switch (index) {
    case USBD_IDX_STR_AS_SPK: s = "DAC Headphone Jack"; break;
    case USBD_IDX_STR_AS_MIC: s = "MEMS Mic";           break;
    default: *length = 0; return NULL;
    }
    USBD_GetString((uint8_t *)s, buf, length);
    return buf;
}

USBD_ClassTypeDef USBD_AUDIO = {
    USBD_AUDIO_Init,
    USBD_AUDIO_DeInit,
    USBD_AUDIO_Setup,
    USBD_AUDIO_EP0_TxReady,
    USBD_AUDIO_EP0_RxReady,
    USBD_AUDIO_DataIn,
    USBD_AUDIO_DataOut,
    USBD_AUDIO_SOF,
    USBD_AUDIO_IsoINIncomplete,
    USBD_AUDIO_IsoOutIncomplete,
    USBD_AUDIO_GetCfgDesc,             /* HS */
    USBD_AUDIO_GetCfgDesc,             /* FS */
    USBD_AUDIO_GetCfgDesc,             /* other speed */
    USBD_AUDIO_GetDeviceQualifierDesc,
    USBD_AUDIO_GetUsrStrDescriptor,
};

/* -------------------------------------------------------------------------
 * Helpers
 * ------------------------------------------------------------------------- */
static void open_spk_endpoints(USBD_HandleTypeDef *pdev)
{
    USBD_LL_OpenEP(pdev, AUDIO_OUT_EP, USBD_EP_TYPE_ISOC, AUDIO_OUT_PACKET_SIZE_MAX);
    pdev->ep_out[AUDIO_OUT_EP & 0x7F].is_used = 1U;
#if AUDIO_HAS_FEEDBACK_EP
    USBD_LL_OpenEP(pdev, AUDIO_FB_EP, USBD_EP_TYPE_ISOC, 3);
    pdev->ep_in[AUDIO_FB_EP & 0x7F].is_used = 1U;
#endif
    USBD_LL_PrepareReceive(pdev, AUDIO_OUT_EP, usb_out_buf, AUDIO_OUT_PACKET_SIZE_MAX);

#if AUDIO_HAS_FEEDBACK_EP
    uint32_t fb = audio_fb_value_q10_14;
    usb_fb_buf[0] = (uint8_t)(fb        & 0xFF);
    usb_fb_buf[1] = (uint8_t)((fb >> 8) & 0xFF);
    usb_fb_buf[2] = (uint8_t)((fb >> 16) & 0xFF);
    USBD_LL_Transmit(pdev, AUDIO_FB_EP, usb_fb_buf, 3);
#endif
}

static void close_spk_endpoints(USBD_HandleTypeDef *pdev)
{
    USBD_LL_CloseEP(pdev, AUDIO_OUT_EP);
    pdev->ep_out[AUDIO_OUT_EP & 0x7F].is_used = 0U;
#if AUDIO_HAS_FEEDBACK_EP
    USBD_LL_CloseEP(pdev, AUDIO_FB_EP);
    pdev->ep_in[AUDIO_FB_EP & 0x7F].is_used = 0U;
#endif
}

static void open_mic_endpoints(USBD_HandleTypeDef *pdev)
{
    USBD_LL_OpenEP(pdev, AUDIO_IN_EP, USBD_EP_TYPE_ISOC, AUDIO_IN_PACKET_SIZE);
    pdev->ep_in[AUDIO_IN_EP & 0x7F].is_used = 1U;
    memset(usb_in_buf, 0, sizeof(usb_in_buf));
    USBD_LL_Transmit(pdev, AUDIO_IN_EP, usb_in_buf, AUDIO_IN_PACKET_SIZE);
}

static void close_mic_endpoints(USBD_HandleTypeDef *pdev)
{
    USBD_LL_CloseEP(pdev, AUDIO_IN_EP);
    pdev->ep_in[AUDIO_IN_EP & 0x7F].is_used = 0U;
}

/* -------------------------------------------------------------------------
 * Init / DeInit
 * ------------------------------------------------------------------------- */
static uint8_t USBD_AUDIO_Init(USBD_HandleTypeDef *pdev, uint8_t cfgidx)
{
    (void)cfgidx;
    memset(&st, 0, sizeof(st));
    return USBD_OK;
}

static uint8_t USBD_AUDIO_DeInit(USBD_HandleTypeDef *pdev, uint8_t cfgidx)
{
    (void)cfgidx;
    if (st.spk_alt) close_spk_endpoints(pdev);
    if (st.mic_alt) close_mic_endpoints(pdev);
    st.spk_alt = 0;
    st.mic_alt = 0;
    audio_on_speaker_alt_change(0);
    audio_on_mic_alt_change(0);
    return USBD_OK;
}

/* -------------------------------------------------------------------------
 * Class-specific request handling
 * ------------------------------------------------------------------------- */
static void handle_fu_get(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
    uint8_t entity = (req->wIndex >> 8) & 0xFF;
    uint8_t selector = (req->wValue >> 8) & 0xFF;

    if (selector == UAC_MUTE_CONTROL) {
        uint8_t v = (entity == UAC_FU_SPK) ? st.spk_mute : st.mic_mute;
        USBD_CtlSendData(pdev, &v, 1);
    } else if (selector == UAC_VOLUME_CONTROL) {
        int16_t v;
        switch (req->bRequest) {
        case UAC_GET_CUR: v = (entity == UAC_FU_SPK) ? st.spk_volume : st.mic_volume; break;
        case UAC_GET_MIN: v = -64 * 256; break;     /* -64 dB */
        case UAC_GET_MAX: v =   0 * 256; break;     /*  0 dB  */
        case UAC_GET_RES: v =   1 * 256; break;     /* 1 dB step */
        default: USBD_CtlError(pdev, req); return;
        }
        USBD_CtlSendData(pdev, (uint8_t *)&v, 2);
    } else {
        USBD_CtlError(pdev, req);
    }
}

static void handle_ep_get(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
    uint8_t selector = (req->wValue >> 8) & 0xFF;

    if (selector == UAC_SAMPLING_FREQ_CONTROL && req->bRequest == UAC_GET_CUR) {
        uint8_t buf[3];
        uint32_t f = audio_out_freq;
        buf[0] = (uint8_t)(f);
        buf[1] = (uint8_t)(f >> 8);
        buf[2] = (uint8_t)(f >> 16);
        USBD_CtlSendData(pdev, buf, 3);
    } else {
        USBD_CtlError(pdev, req);
    }
}

static uint8_t USBD_AUDIO_Setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
    uint16_t status = 0;

    switch (req->bmRequest & USB_REQ_TYPE_MASK) {
    case USB_REQ_TYPE_CLASS: {
        uint8_t recipient = req->bmRequest & USB_REQ_RECIPIENT_MASK;
        if (recipient == USB_REQ_RECIPIENT_INTERFACE) {
            uint8_t entity = (req->wIndex >> 8) & 0xFF;
            if (req->bmRequest & 0x80) {
                /* GET on feature unit */
                if (entity == UAC_FU_SPK || entity == UAC_FU_MIC) {
                    handle_fu_get(pdev, req);
                } else {
                    USBD_CtlError(pdev, req);
                }
            } else {
                /* SET on feature unit -- collect DATA stage */
                uint8_t selector = (req->wValue >> 8) & 0xFF;
                st.ctl_pending  = 1;
                st.ctl_request  = selector;
                st.ctl_entity   = entity;
                st.ctl_target   = 'F';
                uint16_t len = (selector == UAC_MUTE_CONTROL) ? 1 : 2;
                if (req->wLength < len) len = req->wLength;
                USBD_CtlPrepareRx(pdev, st.ctl_buf, len);
            }
        } else if (recipient == USB_REQ_RECIPIENT_ENDPOINT) {
            if (req->bmRequest & 0x80) {
                handle_ep_get(pdev, req);
            } else {
                uint8_t selector = (req->wValue >> 8) & 0xFF;
                st.ctl_pending  = 1;
                st.ctl_request  = selector;
                st.ctl_target   = 'E';
                st.ctl_endpoint = req->wIndex & 0xFF;
                uint16_t len = (selector == UAC_SAMPLING_FREQ_CONTROL) ? 3 : 0;
                if (req->wLength < len) len = req->wLength;
                USBD_CtlPrepareRx(pdev, st.ctl_buf, len);
            }
        }
        break;
    }

    case USB_REQ_TYPE_STANDARD:
        switch (req->bRequest) {
        case USB_REQ_GET_STATUS:
            if (pdev->dev_state == USBD_STATE_CONFIGURED) {
                USBD_CtlSendData(pdev, (uint8_t *)&status, 2);
            } else {
                USBD_CtlError(pdev, req);
            }
            break;

        case USB_REQ_GET_DESCRIPTOR:
            if ((req->wValue >> 8) == 0x24) {           /* CS_INTERFACE */
                USBD_CtlSendData(pdev, USBD_AUDIO_CfgDesc + 18,
                                 (req->wLength < CFG_TOTAL_LEN - 18) ? req->wLength
                                                                     : CFG_TOTAL_LEN - 18);
            } else {
                USBD_CtlError(pdev, req);
            }
            break;

        case USB_REQ_GET_INTERFACE: {
            uint8_t alt = 0;
            if (req->wIndex == AUDIO_AS_INTERFACE_SPK) alt = st.spk_alt;
            else if (req->wIndex == AUDIO_AS_INTERFACE_MIC) alt = st.mic_alt;
            USBD_CtlSendData(pdev, &alt, 1);
            break;
        }

        case USB_REQ_SET_INTERFACE: {
            uint8_t alt = req->wValue & 0xFF;
            if (req->wIndex == AUDIO_AS_INTERFACE_SPK) {
                if (alt > 1) { USBD_CtlError(pdev, req); break; }
                if (alt != st.spk_alt) {
                    if (alt == 1) open_spk_endpoints(pdev);
                    else          close_spk_endpoints(pdev);
                    st.spk_alt = alt;
                    audio_on_speaker_alt_change(alt);
                }
            } else if (req->wIndex == AUDIO_AS_INTERFACE_MIC) {
                if (alt > 1) { USBD_CtlError(pdev, req); break; }
                if (alt != st.mic_alt) {
                    if (alt == 1) open_mic_endpoints(pdev);
                    else          close_mic_endpoints(pdev);
                    st.mic_alt = alt;
                    audio_on_mic_alt_change(alt);
                }
            }
            break;
        }
        default:
            USBD_CtlError(pdev, req);
            break;
        }
        break;

    default:
        USBD_CtlError(pdev, req);
        break;
    }
    return USBD_OK;
}

static uint8_t USBD_AUDIO_EP0_RxReady(USBD_HandleTypeDef *pdev)
{
    if (!st.ctl_pending) return USBD_OK;

    if (st.ctl_target == 'F') {
        if (st.ctl_request == UAC_MUTE_CONTROL) {
            if (st.ctl_entity == UAC_FU_SPK) {
                st.spk_mute = st.ctl_buf[0];
                audio_on_spk_mute_change(st.spk_mute);
            } else {
                st.mic_mute = st.ctl_buf[0];
                audio_on_mic_mute_change(st.mic_mute);
            }
        } else if (st.ctl_request == UAC_VOLUME_CONTROL) {
            int16_t v = (int16_t)(st.ctl_buf[0] | (st.ctl_buf[1] << 8));
            if (st.ctl_entity == UAC_FU_SPK) st.spk_volume = v;
            else                              st.mic_volume = v;
        }
    } else if (st.ctl_target == 'E') {
        if (st.ctl_request == UAC_SAMPLING_FREQ_CONTROL) {
            uint32_t f = (uint32_t)st.ctl_buf[0]
                       | ((uint32_t)st.ctl_buf[1] << 8)
                       | ((uint32_t)st.ctl_buf[2] << 16);
            if (f != audio_out_freq) {
                audio_out_freq = f;
                audio_on_rate_changed(f);
            }
        }
    }
    st.ctl_pending = 0;
    return USBD_OK;
}

static uint8_t USBD_AUDIO_EP0_TxReady(USBD_HandleTypeDef *pdev)
{
    (void)pdev;
    return USBD_OK;
}

/* -------------------------------------------------------------------------
 * Isoc data callbacks
 * ------------------------------------------------------------------------- */
static uint8_t USBD_AUDIO_DataOut(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    if (epnum == (AUDIO_OUT_EP & 0x7F)) {
        extern volatile uint32_t out_ring_overruns;
        extern volatile uint32_t out_dropped_samples;
        extern volatile uint32_t usb_out_packets;
        extern volatile uint32_t usb_out_samples_total;
        extern volatile uint32_t usb_out_min_stereo;
        extern volatile uint32_t usb_out_max_stereo;
        uint32_t len = USBD_LL_GetRxDataSize(pdev, epnum);
        uint32_t samples = len / 2U;
        samples &= ~1U;   /* keep stereo-pair aligned in case host sends odd len */

        uint32_t stereo = samples / 2U;
        if (stereo > 0 && stereo < usb_out_min_stereo) usb_out_min_stereo = stereo;
        if (stereo > usb_out_max_stereo) usb_out_max_stereo = stereo;
        usb_out_samples_total += samples;

        uint32_t wrote = ringbuf_write(&audio_out_ring, (int16_t *)usb_out_buf, samples);
        if (wrote < samples) {
            out_ring_overruns++;
            out_dropped_samples += (samples - wrote);
        }
        usb_out_packets++;
        USBD_LL_PrepareReceive(pdev, AUDIO_OUT_EP, usb_out_buf, AUDIO_OUT_PACKET_SIZE_MAX);
    }
    return USBD_OK;
}

static uint8_t USBD_AUDIO_DataIn(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    uint8_t ep = epnum | 0x80;

#if AUDIO_HAS_FEEDBACK_EP
    if (ep == AUDIO_FB_EP) {
        uint32_t fb = audio_fb_value_q10_14;
        usb_fb_buf[0] = (uint8_t)(fb        & 0xFF);
        usb_fb_buf[1] = (uint8_t)((fb >> 8) & 0xFF);
        usb_fb_buf[2] = (uint8_t)((fb >> 16) & 0xFF);
        USBD_LL_Transmit(pdev, AUDIO_FB_EP, usb_fb_buf, 3);
        return USBD_OK;
    }
#endif

    if (ep == AUDIO_IN_EP) {
        const uint32_t samples = AUDIO_IN_PACKET_SIZE / 2U;
        extern volatile uint32_t in_ring_underruns;
        extern volatile uint32_t in_ring_min_fill;
        extern volatile uint8_t  mic_muted_flag;
        uint32_t fill_before = ringbuf_fill(&audio_in_ring);
        if (fill_before < in_ring_min_fill) in_ring_min_fill = fill_before;
        uint32_t got = ringbuf_read_padded(&audio_in_ring, (int16_t *)usb_in_buf, samples);
        if (got < samples) in_ring_underruns++;
        if (mic_muted_flag) {
            memset(usb_in_buf, 0, AUDIO_IN_PACKET_SIZE);
        }
        USBD_LL_Transmit(pdev, AUDIO_IN_EP, usb_in_buf, AUDIO_IN_PACKET_SIZE);
    }
    return USBD_OK;
}

/* -------------------------------------------------------------------------
 * SOF + iso recovery
 * ------------------------------------------------------------------------- */
static uint8_t USBD_AUDIO_SOF(USBD_HandleTypeDef *pdev)
{
    (void)pdev;
    audio_on_sof();
    return USBD_OK;
}

static uint8_t USBD_AUDIO_IsoINIncomplete(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    /* The previous IN packet wasn't read by the host -- flush + retry. */
    uint8_t ep = epnum | 0x80;
    USBD_LL_FlushEP(pdev, ep);
#if AUDIO_HAS_FEEDBACK_EP
    if (ep == AUDIO_FB_EP) {
        uint32_t fb = audio_fb_value_q10_14;
        usb_fb_buf[0] = (uint8_t)(fb        & 0xFF);
        usb_fb_buf[1] = (uint8_t)((fb >> 8) & 0xFF);
        usb_fb_buf[2] = (uint8_t)((fb >> 16) & 0xFF);
        USBD_LL_Transmit(pdev, AUDIO_FB_EP, usb_fb_buf, 3);
        return USBD_OK;
    }
#endif
    if (ep == AUDIO_IN_EP) {
        ringbuf_read_padded(&audio_in_ring, (int16_t *)usb_in_buf, AUDIO_IN_PACKET_SIZE / 2U);
        USBD_LL_Transmit(pdev, AUDIO_IN_EP, usb_in_buf, AUDIO_IN_PACKET_SIZE);
    }
    return USBD_OK;
}

static uint8_t USBD_AUDIO_IsoOutIncomplete(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    if (epnum == (AUDIO_OUT_EP & 0x7F)) {
        extern volatile uint32_t usb_out_incomplete;
        usb_out_incomplete++;
        USBD_LL_PrepareReceive(pdev, AUDIO_OUT_EP, usb_out_buf, AUDIO_OUT_PACKET_SIZE_MAX);
    }
    return USBD_OK;
}

/* -------------------------------------------------------------------------
 * Descriptor accessors
 * ------------------------------------------------------------------------- */
static uint8_t *USBD_AUDIO_GetCfgDesc(uint16_t *length)
{
    *length = sizeof(USBD_AUDIO_CfgDesc);
    return USBD_AUDIO_CfgDesc;
}

static uint8_t *USBD_AUDIO_GetDeviceQualifierDesc(uint16_t *length)
{
    *length = sizeof(USBD_AUDIO_DeviceQualifierDesc);
    return USBD_AUDIO_DeviceQualifierDesc;
}
