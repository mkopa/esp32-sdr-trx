/*
 * Board wiring of the STM32H503 bridge. Every pin below must be checked against
 * the schematic of the board you build: the alternate-function numbers are the
 * ones from the STM32H503 datasheet, but the board choice is yours.
 *
 *   ESP32 link   SPI1 slave, full duplex       SCK PA5, MISO PA6, MOSI PA7, NSS PA4 (AF5)
 *   Line-in      SPI2 as I2S master, RX         CK PB13, WS PB12, SD in PB14 (AF5)
 *   USB          USB 2.0 full speed device      DM PA11, DP PA12 (AF10)
 *
 * The clocks: HSE 24 MHz crystal (assumed on the board; the ST NUCLEO-H503RB has one) through
 * PLL1 to 248 MHz for the core; HSI48 with CRS (synchronised to USB SOF) for the USB peripheral;
 * the I2S kernel clock is PLL1Q (248 MHz), so the I2S bit clock is 125 kHz x 64 = 8 MHz,
 * which 248 MHz divides exactly.
 */
#ifndef IQSTREAM_STM32H503_BOARD_H
#define IQSTREAM_STM32H503_BOARD_H

void board_clock_init(void);

/* Enables the GPDMA controller and its interrupts (used by SPI1 and I2S DMA). */
void board_dma_init(void);

#endif
