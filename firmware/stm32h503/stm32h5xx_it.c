/*
 * Interrupt vectors that are not in the HAL. SysTick belongs to ThreadX (its port
 * defines SysTick_Handler); the HAL time base is TIM6 (stm32h5xx_hal_timebase_tim.c).
 */
#include "linein.h"
#include "spi_link.h"
#include "stm32h5xx_hal.h"
#include "usb_app.h"

/* HAL time base (TIM6, stm32h5xx_hal_timebase_tim.c): HAL_GetTick and the HAL timeouts. */
extern TIM_HandleTypeDef htim6;

void USB_DRD_FS_IRQHandler(void)
{
    usb_app_irq();
}

void GPDMA1_Channel0_IRQHandler(void)
{
    spi_link_dma_rx_irq();
}

void GPDMA1_Channel1_IRQHandler(void)
{
    spi_link_dma_tx_irq();
}

void GPDMA1_Channel2_IRQHandler(void)
{
    linein_dma_irq();
}

void SPI1_IRQHandler(void)
{
    spi_link_irq();
}

void TIM6_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim6);
}

void NMI_Handler(void)
{
    for (;;) {
    }
}

/* HardFault_Handler is provided by the ThreadX Cortex-M33 port (tx_initialize_low_level.S),
 * which spins there, so it is not defined here. */
