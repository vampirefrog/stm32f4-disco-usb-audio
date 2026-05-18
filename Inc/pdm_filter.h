/* Decimate a 1-bit PDM bitstream to 16-bit PCM at fs_in / decimation.
 *
 * Used for the MP45DT02 MEMS mic on the F4-Discovery: 1.024 MHz PDM in,
 * 16 kHz PCM out (decimation = 64). Implemented as a 5th-order CIC
 * (Hogenauer) decimator followed by a 1-pole high-pass DC-blocker.
 *
 * Quality is decent for voice; not studio quality. The proper next step
 * would be a halfband FIR for sharper anti-aliasing, but the 5th-order CIC
 * is usually good enough at 64x decimation.
 */

#ifndef PDM_FILTER_H
#define PDM_FILTER_H

#include <stdint.h>
#include <stddef.h>

#define PDM_CIC_ORDER  5

typedef struct {
    /* Integrators (run at PDM rate) and comb stages (run at decimated rate). */
    int32_t  integ[PDM_CIC_ORDER];
    int32_t  comb [PDM_CIC_ORDER];
    int32_t  comb_d[PDM_CIC_ORDER];
    uint32_t count;
    uint32_t decimation;
    int32_t  output_shift;

    /* DC-blocking high-pass: y[n] = x[n] - x[n-1] + alpha*y[n-1]
     * alpha in Q15 (32767 = 1.0). Default ~32440 gives -3 dB ~ 20 Hz at 16 kHz. */
    int32_t  hpf_x_prev;
    int32_t  hpf_y_prev;
    int32_t  hpf_alpha_q15;
} pdm_cic_t;

void pdm_cic_init(pdm_cic_t *f, uint32_t decimation);

/* Feed `n_words` 16-bit words from the I2S RX DMA buffer. Each word holds
 * 16 PDM bits in time order: bit 15 = first received, bit 0 = last
 * received. Emits one int16_t PCM sample per `decimation` PDM bits into
 * `out`. Returns the number of PCM samples produced. */
uint32_t pdm_cic_process(pdm_cic_t *f, const int16_t *words, uint32_t n_words, int16_t *out);

#endif
