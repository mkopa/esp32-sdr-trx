/*
 * Line-in: stereo samples from an external I2S codec (SPI2 as I2S master, RX, circular DMA).
 * The samples go to g_linein_fifo and from there into the SPI frames to the ESP32.
 */
#ifndef IQSTREAM_STM32H503_LINEIN_H
#define IQSTREAM_STM32H503_LINEIN_H

void linein_init(void);
void linein_start(void);

/* Interrupt entry for GPDMA1 channel 2 (I2S receive). */
void linein_dma_irq(void);

#endif
