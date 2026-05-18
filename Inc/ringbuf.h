/* Lock-free single-producer / single-consumer ring buffer of int16_t.
 *
 * Used to decouple the USB ISRs from the I2S DMA half/full callbacks.
 * Each side touches only its own index (write_idx for the producer,
 * read_idx for the consumer), so no critical section is needed as long as
 * each role really is single-writer / single-reader. Indices are uint32_t
 * and free-running, masked on access -- size must be power of two.
 */

#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    int16_t          *buf;
    uint32_t          size;        /* power of two */
    uint32_t          mask;
    volatile uint32_t write_idx;   /* producer */
    volatile uint32_t read_idx;    /* consumer */
} ringbuf_t;

void     ringbuf_init   (ringbuf_t *rb, int16_t *storage, uint32_t size_samples);
void     ringbuf_reset  (ringbuf_t *rb);
uint32_t ringbuf_fill   (const ringbuf_t *rb);
uint32_t ringbuf_free   (const ringbuf_t *rb);

/* Returns number actually written/read (may be less than requested if the
 * buffer is full/empty). */
uint32_t ringbuf_write  (ringbuf_t *rb, const int16_t *src, uint32_t n);
uint32_t ringbuf_read   (ringbuf_t *rb,       int16_t *dst, uint32_t n);

/* Read n samples, padding with silence if not enough are available.
 * Returns the number of *real* samples copied; the rest are zeroed. */
uint32_t ringbuf_read_padded(ringbuf_t *rb, int16_t *dst, uint32_t n);

#endif
