/*
 * USB descriptors. See usb_desc.h.
 *
 * Layout of the configuration (174 bytes):
 *   config 9 | IAD audio 8 | AudioControl 9 + header 9 + input terminal 12 + output terminal 9 |
 *   AudioStreaming alt 0 9 + alt 1 9 + AS general 7 + format I 11 + iso IN 9 + iso general 7 |
 *   IAD CDC 8 | comm 9 + header 5 + call management 5 + ACM 4 + union 5 + notify 7 |
 *   data 9 + bulk IN 7 + bulk OUT 7
 */
#include <stddef.h>

#include "usb_desc.h"

#define U16(v) ((v) & 0xFF), (((v) >> 8) & 0xFF)

#define USB_DESC_DEVICE_BYTES                                                                   \
    0x12, 0x01,                 /* bLength, bDescriptorType = DEVICE */                        \
    U16(0x0200),                /* bcdUSB 2.00 */                                              \
    0xEF, 0x02, 0x01,           /* composite: interface association descriptors */             \
    0x40,                       /* bMaxPacketSize0 */                                          \
    U16(USB_DESC_VID), U16(USB_DESC_PID),                                                       \
    U16(0x0100),                /* bcdDevice */                                                \
    0x01, 0x02, 0x03,           /* iManufacturer, iProduct, iSerialNumber */                   \
    0x01                        /* bNumConfigurations */

#define USB_DESC_CONFIG_BYTES                                                                   \
    /* Configuration: 4 interfaces, bus powered, 100 mA. wTotalLength = 174. */                \
    0x09, 0x02, U16(174), 0x04, 0x01, 0x00, 0x80, 0x32,                                         \
    /* IAD: audio function, interfaces 0-1. */                                                 \
    0x08, 0x0B, 0x00, 0x02, 0x01, 0x00, 0x00, 0x00,                                             \
    /* AudioControl interface 0, no endpoints, class 01 subclass 01. */                        \
    0x09, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00,                                       \
    /* CS AudioControl header: total 30 bytes (header + IT + OT), one streaming interface. */  \
    0x09, 0x24, 0x01, U16(0x0100), U16(30), 0x01, 0x01,                                         \
    /* Input terminal 1: microphone, 2 channels L|R. Fed by the I/Q samples. */               \
    0x0C, 0x24, 0x02, 0x01, U16(0x0201), 0x00, 0x02, U16(0x0003), 0x00, 0x00,                  \
    /* Output terminal 2: USB streaming (IN to the host). */                                   \
    0x09, 0x24, 0x03, 0x02, U16(0x0101), 0x00, 0x01, 0x00,                                      \
    /* AudioStreaming interface 1, alt 0: no bandwidth. */                                     \
    0x09, 0x04, 0x01, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00,                                       \
    /* AudioStreaming interface 1, alt 1: operational, one isochronous IN endpoint. */         \
    0x09, 0x04, 0x01, 0x01, 0x01, 0x01, 0x02, 0x00, 0x00,                                       \
    /* CS AS general: terminal link 2, delay 1, PCM. */                                        \
    0x07, 0x24, 0x01, 0x02, 0x01, U16(0x0001),                                                  \
    /* CS format type I: 2 channels, 2-byte subframes, 16 bit, one fixed rate. */              \
    0x0B, 0x24, 0x02, 0x01, 0x02, 0x02, 0x10, 0x01, 0x48, 0xE8, 0x01,                           \
    /* Standard isochronous IN endpoint 0x81: 500 bytes per 1 ms frame, no sync. */            \
    0x09, 0x05, USB_EP_AUDIO_IN, 0x01, U16(USB_AUDIO_PACKET_BYTES), 0x01, 0x00, 0x00,           \
    /* CS isochronous endpoint general. */                                                     \
    0x07, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00,                                                   \
    /* IAD: CDC ACM, interfaces 2-3. */                                                        \
    0x08, 0x0B, 0x02, 0x02, 0x02, 0x02, 0x00, 0x00,                                             \
    /* CDC communication interface 2: one interrupt endpoint. */                               \
    0x09, 0x04, 0x02, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00,                                       \
    /* CDC header, ACM, union and call management functional descriptors. */                  \
    0x05, 0x24, 0x00, U16(0x0110),                                                              \
    0x05, 0x24, 0x01, 0x00, 0x03,                                                               \
    0x04, 0x24, 0x02, 0x02,                                                                     \
    0x05, 0x24, 0x06, 0x02, 0x03,                                                               \
    /* Notification endpoint 0x83: interrupt, 16 bytes, 16 ms. */                              \
    0x07, 0x05, USB_EP_CDC_NOTIFY, 0x03, U16(16), 0x10,                                         \
    /* CDC data interface 3: bulk IN 0x84 and bulk OUT 0x02, 64 bytes. */                      \
    0x09, 0x04, 0x03, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00,                                       \
    0x07, 0x05, USB_EP_CDC_IN, 0x02, U16(USB_CDC_PACKET_BYTES), 0x00,                           \
    0x07, 0x05, USB_EP_CDC_OUT, 0x02, U16(USB_CDC_PACKET_BYTES), 0x00

const uint8_t usb_desc_config[] = {USB_DESC_CONFIG_BYTES};
const uint32_t usb_desc_config_len = sizeof usb_desc_config;

const uint8_t usb_desc_fs_framework[] = {USB_DESC_DEVICE_BYTES, USB_DESC_CONFIG_BYTES};
const uint32_t usb_desc_fs_framework_len = sizeof usb_desc_fs_framework;

/* String descriptors: index 1 manufacturer, 2 product, 3 serial number. */
static const char *const usb_strings[3] = {
    "ESP32 SDR bridge",
    "STM32H503 I/Q audio and control",
    "0001",
};

uint32_t usb_desc_strings(uint8_t *buf, uint32_t cap)
{
    uint32_t used = 0;
    /* Index 0: the language list, English (US). */
    static const uint8_t langid[4] = {0x04, 0x03, 0x09, 0x04};
    for (size_t i = 0; i < sizeof langid; i++) {
        if (buf && used < cap) {
            buf[used] = langid[i];
        }
        used++;
    }
    for (size_t s = 0; s < sizeof usb_strings / sizeof usb_strings[0]; s++) {
        const char *text = usb_strings[s];
        size_t chars = 0;
        while (text[chars]) {
            chars++;
        }
        uint32_t len = (uint32_t)(2 + 2 * chars);
        if (buf && used + len <= cap) {
            buf[used] = (uint8_t)len;
            buf[used + 1] = 0x03; /* STRING */
            for (size_t c = 0; c < chars; c++) {
                buf[used + 2 + 2 * c] = (uint8_t)text[c];
                buf[used + 3 + 2 * c] = 0;
            }
        }
        used += len;
    }
    return used;
}
