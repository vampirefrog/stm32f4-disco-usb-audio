/* USB Audio Class 1.0 implementation, custom (not ST's stock middleware).
 *
 * Supports:
 *   - One AS (audio streaming) interface for speaker (OUT), alt 0 = idle, alt 1 = active
 *   - One AS interface for mic (IN), alt 0 = idle, alt 1 = active
 *   - Multi-rate via Sampling Frequency endpoint control
 *   - Mute + volume on both feature units
 *   - Sync strategy is compile-time (see audio_config.h)
 */

#ifndef USBD_AUDIO_H
#define USBD_AUDIO_H

#include "usbd_ioreq.h"
#include "audio_config.h"
#include "ringbuf.h"

/* Entity IDs -- referenced by both descriptors and class requests. */
#define UAC_IT_MIC          0x01    /* input terminal: microphone        */
#define UAC_FU_MIC          0x02    /* feature unit: mic                 */
#define UAC_OT_USB          0x03    /* output terminal: USB streaming IN */
#define UAC_IT_USB          0x04    /* input terminal: USB streaming OUT */
#define UAC_FU_SPK          0x05    /* feature unit: speaker             */
#define UAC_OT_SPK          0x06    /* output terminal: headphones       */

/* Class-specific request codes (UAC1 §A.9) */
#define UAC_SET_CUR         0x01
#define UAC_GET_CUR         0x81
#define UAC_GET_MIN         0x82
#define UAC_GET_MAX         0x83
#define UAC_GET_RES         0x84

/* Feature unit control selectors (UAC1 §A.10.2) */
#define UAC_MUTE_CONTROL    0x01
#define UAC_VOLUME_CONTROL  0x02

/* Endpoint control selectors (UAC1 §A.10.5) */
#define UAC_SAMPLING_FREQ_CONTROL  0x01

/* String descriptor indices for per-interface friendly names. Standard
 * indices 0..5 are claimed by usbd_desc.c; we start at 6. */
#define USBD_IDX_STR_AS_SPK     0x06U
#define USBD_IDX_STR_AS_MIC     0x07U

extern USBD_ClassTypeDef USBD_AUDIO;

/* Shared with main.c: PCM ring buffers. */
extern ringbuf_t audio_out_ring;   /* host -> device, fed by USB, consumed by I2S3 */
extern ringbuf_t audio_in_ring;    /* device -> host, fed by PDM,  consumed by USB */

/* Currently negotiated playback sample rate (Hz) -- updated by class request. */
extern volatile uint32_t audio_out_freq;

/* Async feedback value (Q10.14 samples per frame). Updated by audio_sync.c
 * in async mode, read by usbd_audio.c each time the feedback EP is loaded. */
extern volatile uint32_t audio_fb_value_q10_14;

/* Status hooks for SOF-based sync work; OK to be empty in other modes. */
void audio_on_sof(void);
void audio_on_speaker_alt_change(uint8_t alt);   /* 0 = idle, 1 = active */
void audio_on_mic_alt_change    (uint8_t alt);
void audio_on_rate_changed      (uint32_t new_freq);
void audio_on_spk_mute_change   (uint8_t mute);  /* 1 = host muted speaker */
void audio_on_mic_mute_change   (uint8_t mute);  /* 1 = host muted mic     */

#endif
