/*
 * Application configuration for the STM32H503 ESP32 <-> USB audio bridge.
 *
 * The H503 has 32 KB of SRAM. The budget below (about 24 KB of data, the rest
 * for stacks and the USBX pool) is why the FIFOs are not larger.
 */
#ifndef IQSTREAM_STM32H503_APP_CONFIG_H
#define IQSTREAM_STM32H503_APP_CONFIG_H

#include "../protocol/esp_link.h"
#include "usb_desc.h"

/* I/Q path, ESP32 -> USB: samples between the SPI completion and the USB audio thread. */
#define APP_IQ_FIFO_FRAMES 768       /* 6.1 ms at 125 ksps: three ESP32 frames */

/* Line-in path, I2S -> ESP32: samples between the I2S DMA and the SPI completion. */
#define APP_LINEIN_FIFO_FRAMES 512   /* 4.1 ms at 125 ksps */

/* I2S DMA ring: two halves, the half-complete and complete callbacks each move one half. */
#define APP_LINEIN_DMA_FRAMES 128    /* frames in the whole ring */

/* Control byte rings between CDC and the SPI control slot. */
#define APP_CTL_RING_BYTES 1024

/* USBX and ThreadX memory pools (see app_threadx.c). */
/* USBX pool: audio stream frames 4 x 516, two CDC and two audio thread stacks of 1 KB, the
 * class and stack structures. 9216 leaves margin; the total SRAM use is checked in the map. */
#define APP_UX_POOL_BYTES 9216
#define APP_TX_POOL_BYTES 4096

/* Audio thread: one USB audio packet per tick. */
#define APP_AUDIO_FRAMES_PER_MS (USB_AUDIO_RATE_HZ / 1000)

#endif
