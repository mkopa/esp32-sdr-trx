/*
 * SPI slave link to the ESP32 (SPI1, full duplex, DMA). See protocol/esp_link.h.
 *
 * One transfer per frame, clocked by the ESP32. The completion handler decodes
 * the ESP32 frame into g_iq_fifo and the control slot into g_ctl_to_host, then
 * builds the reply from g_linein_fifo and g_ctl_to_esp and re-arms the DMA
 * before the next frame starts.
 */
#ifndef IQSTREAM_STM32H503_SPI_LINK_H
#define IQSTREAM_STM32H503_SPI_LINK_H

#include <stdint.h>

typedef struct {
    uint32_t frames;       /* completed transfers */
    uint32_t bad_frames;   /* frames refused by magic, length or CRC */
    uint32_t lost_frames;  /* frames the ESP32 numbered but never delivered */
    uint32_t hal_errors;   /* SPI or DMA errors; the link is re-armed after each */
    uint32_t linein_short; /* replies sent with silence because line-in had no samples */
} spi_link_stats_t;

void spi_link_init(void);
void spi_link_start(void);
void spi_link_stats(spi_link_stats_t *out);

/* Interrupt entries: GPDMA1 channels 0 (receive) and 1 (transmit), and SPI1 itself. The HAL
 * ends a DMA transfer on the SPI end-of-transfer interrupt, so SPI1 must be serviced for the
 * frame callbacks to run. */
void spi_link_dma_rx_irq(void);
void spi_link_dma_tx_irq(void);
void spi_link_irq(void);

#endif
