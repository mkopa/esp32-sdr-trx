/*
 * HAL configuration for the STM32H503 bridge: the modules this firmware uses are
 * switched on here, then the ST template (path given by APP_HAL_CONF_TEMPLATE in
 * the Makefile, from the STM32CubeH5 checkout) supplies everything else.
 */
#ifndef IQSTREAM_STM32H503_HAL_CONF_H
#define IQSTREAM_STM32H503_HAL_CONF_H

#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_I2S_MODULE_ENABLED
#define HAL_ICACHE_MODULE_ENABLED
#define HAL_PCD_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_SPI_MODULE_ENABLED
#define HAL_TIM_MODULE_ENABLED /* HAL time base on TIM6 */

#include APP_HAL_CONF_TEMPLATE

#endif
