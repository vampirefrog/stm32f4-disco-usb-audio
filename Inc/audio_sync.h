/* Clock-domain sync between USB host and I2S DAC. The chosen strategy is
 * picked by USB_SYNC_MODE in audio_config.h:
 *
 *   USB_SYNC_ASYNC:        audio_sync_update_feedback() runs from SOF and
 *                          publishes a Q10.14 samples-per-frame value the
 *                          USB feedback EP transmits back to the host.
 *   USB_SYNC_ADAPTIVE:     audio_sync_update_feedback() nudges PLLI2S_N
 *                          when ring fill diverges from target.
 *   USB_SYNC_SYNCHRONOUS:  audio_sync_update_feedback() is a software PLL
 *                          slaving PLLI2S_N to USB SOF interval (estimated
 *                          from the OTG_FS frame counter).
 */

#ifndef AUDIO_SYNC_H
#define AUDIO_SYNC_H

#include <stdint.h>
#include <stdbool.h>

void audio_sync_init      (uint32_t sample_rate);
int  audio_sync_set_rate  (uint32_t sample_rate);     /* reconfig PLLI2S+I2S */
void audio_sync_update_feedback(uint32_t ring_fill_samples, uint32_t target_fill);

/* For PDM: we drive I2S2 at ~1.024 MHz regardless of playback rate.
 * Use APB1 derived clock; setup is in audio_sync_init_pdm(). */
int  audio_sync_init_pdm  (void);

#endif
