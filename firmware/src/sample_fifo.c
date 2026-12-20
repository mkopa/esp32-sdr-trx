/*
 * Stereo sample FIFO. See sample_fifo.h.
 */
#include <string.h>

#include "sample_fifo.h"

#define FENCE() __atomic_thread_fence(__ATOMIC_ACQ_REL)

void sf_init(sample_fifo_t *f, int16_t *storage, uint32_t cap_frames)
{
    f->buf = storage;
    f->cap = cap_frames;
    f->rd = 0;
    f->wr = 0;
    f->overruns = 0;
    f->underruns = 0;
}

uint32_t sf_level(const sample_fifo_t *f)
{
    FENCE();
    return f->wr - f->rd; /* unsigned wrap keeps this correct across the 2^32 boundary */
}

uint32_t sf_write(sample_fifo_t *f, const int16_t *lr, uint32_t frames)
{
    uint32_t free_frames = f->cap - sf_level(f);
    uint32_t n = frames < free_frames ? frames : free_frames;
    uint32_t wr = f->wr;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t slot = (wr + i) & (f->cap - 1);
        f->buf[2 * slot] = lr[2 * i];
        f->buf[2 * slot + 1] = lr[2 * i + 1];
    }
    FENCE(); /* sample data must be visible before the index moves */
    f->wr = wr + n;
    if (n < frames) {
        f->overruns += frames - n;
    }
    return n;
}

uint32_t sf_read(sample_fifo_t *f, int16_t *lr, uint32_t frames)
{
    uint32_t avail = sf_level(f);
    uint32_t n = frames < avail ? frames : avail;
    uint32_t rd = f->rd;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t slot = (rd + i) & (f->cap - 1);
        lr[2 * i] = f->buf[2 * slot];
        lr[2 * i + 1] = f->buf[2 * slot + 1];
    }
    if (n < frames) {
        memset(&lr[2 * n], 0, (size_t)(frames - n) * 2 * sizeof(int16_t));
        f->underruns += frames - n;
    }
    FENCE(); /* the data has been copied before the producer may reuse the slots */
    f->rd = rd + n;
    return n;
}
