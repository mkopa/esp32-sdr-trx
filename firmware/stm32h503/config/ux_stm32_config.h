/*
 * USBX STM32 controller configuration: the STM32H5 USB_DRD_FS controller has 8 endpoints.
 * Same content as the ST example's USBX/Target/ux_stm32_config.h.
 */
#ifndef IQSTREAM_STM32H503_UX_STM32_CONFIG_H
#define IQSTREAM_STM32H503_UX_STM32_CONFIG_H

#include "stm32h5xx_hal.h"

#define UX_DCD_STM32_MAX_ED 8
#define UX_HCD_STM32_MAX_NB_CHANNELS 8

#endif
