/*
 * USB descriptors of the STM32H503 bridge: a composite device with
 *   - USB Audio class 1.0, one IN stream: 2 channels, 16 bit, 125 kHz
 *     (left = I, right = Q from the ESP32)
 *   - USB CDC ACM: the control port (host -> ESP32 control protocol bytes)
 *
 * Plain data and string builders with no HAL or USBX dependency, so the layout
 * can be checked on the host (firmware/tools/usb_desc_selftest.c).
 */
#ifndef IQSTREAM_STM32H503_USB_DESC_H
#define IQSTREAM_STM32H503_USB_DESC_H

#include <stdint.h>

/* pid.codes test identifiers. Replace before any product release. */
#define USB_DESC_VID 0x1209
#define USB_DESC_PID 0x0001

/* Audio: interface 0 = AudioControl, 1 = AudioStreaming (IN). CDC: 2 = comm, 3 = data. */
#define USB_IF_AUDIO_CONTROL 0
#define USB_IF_AUDIO_STREAM 1
#define USB_IF_CDC_COMM 2
#define USB_IF_CDC_DATA 3

#define USB_EP_AUDIO_IN 0x81   /* isochronous */
#define USB_EP_CDC_NOTIFY 0x83 /* interrupt */
#define USB_EP_CDC_IN 0x84     /* bulk, device -> host */
#define USB_EP_CDC_OUT 0x02    /* bulk, host -> device */

#define USB_AUDIO_CHANNELS 2
#define USB_AUDIO_BITS 16
#define USB_AUDIO_RATE_HZ 125000
/* One packet per 1 ms frame: 125 stereo frames of 4 bytes. */
#define USB_AUDIO_PACKET_BYTES 500
#define USB_CDC_PACKET_BYTES 64

/* Full-speed framework: device descriptor followed by the configuration descriptor. */
extern const uint8_t usb_desc_fs_framework[];
extern const uint32_t usb_desc_fs_framework_len;

/* The configuration descriptor alone (inside the framework), for the host check. */
extern const uint8_t usb_desc_config[];
extern const uint32_t usb_desc_config_len;

/*
 * Strings for the USBX string framework: index 0 (language list) followed by
 * manufacturer, product and serial number. Returns the number of bytes written to
 * buf (at most cap). Calls with cap 0 return the length needed.
 */
uint32_t usb_desc_strings(uint8_t *buf, uint32_t cap);

#endif
