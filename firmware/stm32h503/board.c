/*
 * Clock tree and DMA controller setup for the STM32H503 bridge. See board.h.
 */
#include "board.h"

#include "stm32h5xx_hal.h"

static void error_halt(void)
{
    __disable_irq();
    for (;;) {
    }
}

void board_clock_init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};
    RCC_PeriphCLKInitTypeDef periph = {0};

    /* Core at the top voltage scale: 248 MHz needs the flash at 5 wait states. */
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);
    while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {
    }

    /* HSE 24 MHz (crystal, same as the ST NUCLEO-H503RB reference) / M12 = 2 MHz;
     * x248 = 496 MHz VCO; /2 = 248 MHz SYSCLK (PLL1P). PLL1Q gives 248 MHz for the I2S.
     * HSI48 feeds USB and is trimmed against the USB start-of-frame by CRS. */
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_HSI48;
    osc.HSEState = RCC_HSE_ON;
    osc.HSI48State = RCC_HSI48_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLL1_SOURCE_HSE;
    osc.PLL.PLLM = 12;
    osc.PLL.PLLN = 248;
    osc.PLL.PLLP = 2;
    osc.PLL.PLLQ = 2;
    osc.PLL.PLLR = 2;
    osc.PLL.PLLRGE = RCC_PLL1_VCIRANGE_1;
    osc.PLL.PLLVCOSEL = RCC_PLL1_VCORANGE_WIDE;
    osc.PLL.PLLFRACN = 0;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        error_halt();
    }

    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 |
                    RCC_CLOCKTYPE_PCLK3;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    clk.APB3CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5) != HAL_OK) {
        error_halt();
    }

    /* The I2S kernel clock is PLL1Q (248 MHz). For 125 kHz, 32-bit channel frames the bit clock
     * is 8 MHz, and 248 / 31 = 8 exactly, so the line-in sample clock has no fractional error. */
    periph.PeriphClockSelection = RCC_PERIPHCLK_SPI2;
    periph.Spi2ClockSelection = RCC_SPI2CLKSOURCE_PLL1Q;
    if (HAL_RCCEx_PeriphCLKConfig(&periph) != HAL_OK) {
        error_halt();
    }

    /* CRS trims HSI48 against the USB SOF, so the USB clock needs no crystal. */
    __HAL_RCC_CRS_CLK_ENABLE();
    RCC_CRSInitTypeDef crs = {0};
    crs.Prescaler = RCC_CRS_SYNC_DIV1;
    crs.Source = RCC_CRS_SYNC_SOURCE_USB;
    crs.Polarity = RCC_CRS_SYNC_POLARITY_RISING;
    crs.ReloadValue = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000, 1000);
    crs.ErrorLimitValue = 34;
    crs.HSI48CalibrationValue = 32;
    HAL_RCCEx_CRSConfig(&crs);

    __HAL_FLASH_SET_PROGRAM_DELAY(FLASH_PROGRAMMING_DELAY_2);
}

void board_dma_init(void)
{
    __HAL_RCC_GPDMA1_CLK_ENABLE();
    HAL_NVIC_SetPriority(GPDMA1_Channel0_IRQn, 6, 0); /* SPI1 receive */
    HAL_NVIC_SetPriority(GPDMA1_Channel1_IRQn, 6, 0); /* SPI1 transmit */
    HAL_NVIC_SetPriority(GPDMA1_Channel2_IRQn, 6, 0); /* SPI2 (I2S) receive */
    HAL_NVIC_EnableIRQ(GPDMA1_Channel0_IRQn);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel1_IRQn);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel2_IRQn);
}
