/*
 * STM32H503: USB audio and control bridge for the ESP32 SDR front end.
 *
 *   ESP32 --SPI1 slave (I/Q, control)--> STM32H503 --USB audio IN (I=L, Q=R)--> PC
 *   PC    --USB CDC (control bytes)----> STM32H503 --SPI1 (control slot)-----> ESP32
 *   codec --I2S (line-in L/R)----------> STM32H503 --SPI1 (reply frames)-----> ESP32
 *
 * Peripheral setup is done here, before the kernel starts. The DMA links are
 * started from tx_application_define (app_threadx.c).
 */
#include "tx_api.h"

#include "board.h"
#include "linein.h"
#include "spi_link.h"
#include "stm32h5xx_hal.h"
#include "streams.h"

int main(void)
{
    HAL_Init();
    board_clock_init();
    board_dma_init();
    streams_init();
    spi_link_init();
    linein_init();

    tx_kernel_enter(); /* does not return: tx_application_define starts the threads */
    return 0;
}
