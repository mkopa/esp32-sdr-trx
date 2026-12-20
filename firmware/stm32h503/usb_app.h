/*
 * USB device stack (USBX on ThreadX): composite audio IN + CDC ACM.
 *
 *   audio IN  (isochronous, 125 kHz, 16 bit stereo): the I/Q frames from the ESP32
 *   CDC ACM   (bulk): control bytes to and from the ESP32 control slot
 */
#ifndef IQSTREAM_STM32H503_USB_APP_H
#define IQSTREAM_STM32H503_USB_APP_H

#include "tx_api.h"
#include "ux_api.h"

/* Creates the USBX system (in its own static memory) and registers the classes. Call from tx_application_define. */
UINT usb_app_init(void);

/* Starts the USB peripheral. Call after usb_app_init, from a thread. */
void usb_app_start(void);

/* Interrupt entry for the USB_DRD_FS vector. */
void usb_app_irq(void);

/* Creates the audio feeder and the two CDC threads on the pool. */
UINT usb_app_threads_create(TX_BYTE_POOL *pool);

#endif
