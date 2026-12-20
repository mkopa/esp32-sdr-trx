/*
 * Stereo sample FIFO between the SPI/I2S DMA side and the USB side.
 *
 * One producer and one consumer (for example the SPI completion handler and a
 * USB thread). Indices are only written by their own side, and the DMA-visible
 * data is published with a release fence before the index moves.
 *
 * A full FIFO drops the new samples and counts them as overruns. An empty FIFO
 * gives silence and counts the missing frames as underruns.
 */
#ifndef IQSTREAM_SRC_SAMPLE_FIFO_H
#define IQSTREAM_SRC_SAMPLE_FIFO_H

#include <stdint.h>

typedef struct {
    int16_t *buf;             /* 2 * cap int16 values: left, right per frame */
    uint32_t cap;             /* frames; a power of two */
    volatile uint32_t rd;     /* read index, owned by the consumer */
    volatile uint32_t wr;     /* write index, owned by the producer */
    volatile uint32_t overruns;  /* frames dropped because the FIFO was full */
    volatile uint32_t underruns; /* frames returned as silence because the FIFO was empty */
} sample_fifo_t;

/* cap_frames must be a power of two. storage must hold 2 * cap_frames int16 values. */
void sf_init(sample_fifo_t *f, int16_t *storage, uint32_t cap_frames);

uint32_t sf_level(const sample_fifo_t *f);

/* Stores up to `frames` stereo frames; returns the number stored. The rest is dropped and counted. */
uint32_t sf_write(sample_fifo_t *f, const int16_t *lr, uint32_t frames);

/* Copies `frames` stereo frames into lr. Missing frames are zeros and counted as underruns. Returns the number of real frames. */
uint32_t sf_read(sample_fifo_t *f, int16_t *lr, uint32_t frames);

#endif
