/*
 * Shared sample and control queues between the DMA side (SPI, I2S) and the
 * thread side (USBX audio, CDC).
 */
#ifndef IQSTREAM_STM32H503_STREAMS_H
#define IQSTREAM_STM32H503_STREAMS_H

#include <stdint.h>

#include "../src/byte_ring.h"
#include "../src/sample_fifo.h"

extern sample_fifo_t g_iq_fifo;     /* ESP32 I/Q frames -> USB audio IN */
extern sample_fifo_t g_linein_fifo; /* I2S line-in -> ESP32 frames */
extern byte_ring g_ctl_to_esp;      /* CDC bytes -> control slot of the next frame */
extern byte_ring g_ctl_to_host;     /* control slot bytes -> CDC */

void streams_init(void);

#endif
