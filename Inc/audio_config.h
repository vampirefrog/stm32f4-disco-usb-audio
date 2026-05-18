/* Project-wide audio config and the *one* knob that picks the sync strategy.
 *
 * Change USB_SYNC_MODE below to try a different clock-drift handling
 * approach. Everything else in the firmware -- descriptors, ISR handling,
 * clock setup -- branches on this macro.
 */

#ifndef AUDIO_CONFIG_H
#define AUDIO_CONFIG_H

#include <stdint.h>

/* -------------------------------------------------------------------------
 * Sync strategy selection
 * ------------------------------------------------------------------------- */
#define USB_SYNC_ASYNC          1   /* feedback EP, free-running PLLI2S       */
#define USB_SYNC_ADAPTIVE       2   /* re-tune PLLI2S from buffer fill        */
#define USB_SYNC_SYNCHRONOUS    3   /* software PLL slaves PLLI2S to SOF      */

#ifndef USB_SYNC_MODE
#define USB_SYNC_MODE           USB_SYNC_ASYNC
#endif

/* -------------------------------------------------------------------------
 * Speaker OUT: 16-bit stereo, multi-rate
 * ------------------------------------------------------------------------- */
#define AUDIO_OUT_CHANNELS      2U
#define AUDIO_OUT_BIT_DEPTH     16U
#define AUDIO_OUT_BYTES_PER_FRAME   (AUDIO_OUT_CHANNELS * (AUDIO_OUT_BIT_DEPTH/8))

/* Supported playback rates declared to the host. PLLI2S has table entries for
 * each (see audio_sync.c). Order matches descriptor SamFreq table. */
#define AUDIO_OUT_NUM_FREQS     8U
extern const uint32_t audio_out_freqs[AUDIO_OUT_NUM_FREQS];   /* in audio_sync.c */

#define AUDIO_OUT_FREQ_DEFAULT  48000U
#define AUDIO_OUT_FREQ_MAX      96000U

/* Worst-case OUT packet size (max samples per 1 ms USB frame). Async mode
 * may send +1 sample/ms during catch-up, so reserve room. */
#define AUDIO_OUT_PACKET_SIZE_MAX \
    ((AUDIO_OUT_FREQ_MAX / 1000U + 1U) * AUDIO_OUT_BYTES_PER_FRAME)

/* -------------------------------------------------------------------------
 * Microphone IN: 16-bit mono @ 16 kHz (fixed, driven by PDM clock)
 * ------------------------------------------------------------------------- */
#define AUDIO_IN_CHANNELS       1U
#define AUDIO_IN_BIT_DEPTH      16U
#define AUDIO_IN_FREQ           16000U
#define AUDIO_IN_BYTES_PER_FRAME    (AUDIO_IN_CHANNELS * (AUDIO_IN_BIT_DEPTH/8))
#define AUDIO_IN_PACKET_SIZE        (AUDIO_IN_FREQ / 1000U * AUDIO_IN_BYTES_PER_FRAME)

/* PDM mic: 1.024 MHz bit clock, decimate by 64 -> 16 kHz PCM. */
#define PDM_BIT_RATE            1024000U
#define PDM_DECIMATION          64U
/* One PCM sample per 64 PDM bits = 8 bytes of PDM. Process 16 PCM samples
 * per DMA half-buffer (1 ms of audio). */
#define PDM_SAMPLES_PER_MS      (AUDIO_IN_FREQ / 1000U)    /* 16 */
#define PDM_BYTES_PER_MS        (PDM_SAMPLES_PER_MS * PDM_DECIMATION / 8U)  /* 128 */

/* -------------------------------------------------------------------------
 * Ring buffers between USB ISRs and I2S DMA callbacks
 *
 * SPSC layout: USB ISR is writer for OUT ring / reader for IN ring; I2S DMA
 * callback is the counterpart.
 *
 * Sizes MUST be powers of two -- ringbuf.c uses (idx & mask) to wrap, which
 * only behaves correctly when size is a power of two. Picked just above
 * 20 ms at the max supported rate:
 *   OUT: 4096 samples = 2048 stereo frames = ~21 ms @ 96 kHz, ~42 ms @ 48 kHz
 *   IN : 512 samples  =  512 mono   frames = 32 ms @ 16 kHz
 * ------------------------------------------------------------------------- */
#define RING_OUT_SAMPLES        8192U
#define RING_IN_SAMPLES         512U

/* Target fill levels (in samples, not frames). Async/Adaptive controllers
 * try to keep the OUT ring near this point. */
#define RING_OUT_TARGET         (RING_OUT_SAMPLES / 2U)

/* -------------------------------------------------------------------------
 * Endpoint addresses
 * ------------------------------------------------------------------------- */
#define AUDIO_OUT_EP            0x01U   /* host -> device, isoc OUT (speaker)  */
#define AUDIO_FB_EP             0x81U   /* device -> host, isoc IN feedback    */
#define AUDIO_IN_EP             0x82U   /* device -> host, isoc IN (mic)       */

#endif /* AUDIO_CONFIG_H */
