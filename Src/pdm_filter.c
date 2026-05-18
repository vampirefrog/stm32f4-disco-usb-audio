/* 5th-order CIC decimator for PDM -> PCM, plus DC-blocking post-filter.
 *
 * Per PDM bit (rate = decimation * Fs_out):
 *   integrators run unconditionally
 * Per output sample (once every `decimation` bits):
 *   comb stages run on the integrator chain output
 *
 * DC gain = D^N. For D=64, N=5 -> 2^30 ~ 10^9. Right-shift by N*log2(D)-15
 * to map peak ±1 PDM input back into int16 range.
 *
 * The CIC has a sinc^N magnitude response that droops in the passband
 * (about -7 dB at half-Nyquist for N=4, slightly worse for N=5) but has
 * deep nulls at every multiple of Fs_out that suppress alias bands well.
 *
 * The 1-pole high-pass after the CIC removes the slow DC drift coming from
 * the MEMS mic's slight static offset, which would otherwise sound like a
 * subsonic rumble + occasional saturation.
 */

#include "pdm_filter.h"

void pdm_cic_init(pdm_cic_t *f, uint32_t decimation)
{
    for (int i = 0; i < PDM_CIC_ORDER; i++) {
        f->integ[i]  = 0;
        f->comb[i]   = 0;
        f->comb_d[i] = 0;
    }
    f->count        = 0;
    f->decimation   = decimation;

    int32_t bits = 0;
    uint32_t g = decimation;
    while (g > 1) { g >>= 1; bits++; }    /* log2(decimation) */
    /* (bits * order) - 15 maps full-scale PDM peak (D^N) to int16 peak.
     * Empirically anything more aggressive clips low-frequency content
     * because the CIC's flat-passband gain is highest at DC. Boost on the
     * host side (pactl set-source-volume) if you need a hotter level. */
    f->output_shift = (bits * PDM_CIC_ORDER) - 15;
    if (f->output_shift < 0) f->output_shift = 0;

    f->hpf_x_prev    = 0;
    f->hpf_y_prev    = 0;
    f->hpf_alpha_q15 = 32440;             /* ~20 Hz HPF at 16 kHz */
}

uint32_t pdm_cic_process(pdm_cic_t *f, const int16_t *words, uint32_t n_words, int16_t *out)
{
    uint32_t produced = 0;

    for (uint32_t w = 0; w < n_words; w++) {
        uint16_t word = (uint16_t)words[w];
        for (int k = 15; k >= 0; k--) {
            int32_t x = ((word >> k) & 1U) ? 1 : -1;

            /* Integrator cascade (unrolled for clarity). */
            f->integ[0] += x;
            f->integ[1] += f->integ[0];
            f->integ[2] += f->integ[1];
            f->integ[3] += f->integ[2];
            f->integ[4] += f->integ[3];

            if (++f->count == f->decimation) {
                f->count = 0;

                int32_t v = f->integ[PDM_CIC_ORDER - 1];

                /* Comb cascade. */
                int32_t prev_in = v;
                for (int i = 0; i < PDM_CIC_ORDER; i++) {
                    int32_t diff = prev_in - f->comb_d[i];
                    f->comb_d[i] = prev_in;
                    prev_in = diff;
                }
                int32_t cic_out = prev_in >> f->output_shift;

                /* DC blocker (1-pole high-pass). Use int64 for the
                 * alpha*y_prev product -- with alpha ~ 32440 and y_prev
                 * possibly approaching ±2^17 during loud transients, the
                 * product overflows int32 (~2^31) and the IIR state
                 * wraps, leaving a persistent buzz until reset. */
                int64_t prod = (int64_t)f->hpf_alpha_q15 * (int64_t)f->hpf_y_prev;
                int32_t y = cic_out - f->hpf_x_prev + (int32_t)(prod >> 15);
                f->hpf_x_prev = cic_out;
                f->hpf_y_prev = y;

                if (y >  32767) y =  32767;
                if (y < -32768) y = -32768;
                out[produced++] = (int16_t)y;
            }
        }
    }
    return produced;
}
