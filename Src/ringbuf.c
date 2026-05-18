#include "ringbuf.h"
#include <string.h>

void ringbuf_init(ringbuf_t *rb, int16_t *storage, uint32_t size_samples)
{
    /* size_samples MUST be a power of two -- the mask wrap below depends on
     * it. Trap loudly if it isn't, so future configs don't silently corrupt
     * audio on the first wrap. */
    extern void Error_Handler(void);
    if (size_samples == 0 || (size_samples & (size_samples - 1U)) != 0) {
        Error_Handler();
    }
    rb->buf       = storage;
    rb->size      = size_samples;
    rb->mask      = size_samples - 1U;
    rb->write_idx = 0;
    rb->read_idx  = 0;
    memset(storage, 0, size_samples * sizeof(int16_t));
}

void ringbuf_reset(ringbuf_t *rb)
{
    rb->write_idx = 0;
    rb->read_idx  = 0;
}

uint32_t ringbuf_fill(const ringbuf_t *rb)
{
    return rb->write_idx - rb->read_idx;
}

uint32_t ringbuf_free(const ringbuf_t *rb)
{
    return rb->size - ringbuf_fill(rb);
}

uint32_t ringbuf_write(ringbuf_t *rb, const int16_t *src, uint32_t n)
{
    uint32_t free = ringbuf_free(rb);
    if (n > free) n = free;

    uint32_t pos = rb->write_idx & rb->mask;
    uint32_t first = rb->size - pos;
    if (first > n) first = n;
    memcpy(&rb->buf[pos], src, first * sizeof(int16_t));
    if (n > first) {
        memcpy(&rb->buf[0], &src[first], (n - first) * sizeof(int16_t));
    }
    __asm volatile ("dmb" ::: "memory");
    rb->write_idx += n;
    return n;
}

uint32_t ringbuf_read(ringbuf_t *rb, int16_t *dst, uint32_t n)
{
    uint32_t fill = ringbuf_fill(rb);
    if (n > fill) n = fill;

    uint32_t pos = rb->read_idx & rb->mask;
    uint32_t first = rb->size - pos;
    if (first > n) first = n;
    memcpy(dst, &rb->buf[pos], first * sizeof(int16_t));
    if (n > first) {
        memcpy(&dst[first], &rb->buf[0], (n - first) * sizeof(int16_t));
    }
    __asm volatile ("dmb" ::: "memory");
    rb->read_idx += n;
    return n;
}

uint32_t ringbuf_read_padded(ringbuf_t *rb, int16_t *dst, uint32_t n)
{
    uint32_t got = ringbuf_read(rb, dst, n);
    if (got < n) {
        memset(&dst[got], 0, (n - got) * sizeof(int16_t));
    }
    return got;
}
