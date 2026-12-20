/*
 * Frame coding for the ESP32 <-> STM32H503 SPI link (see protocol/esp_link.h).
 * Pure C, no hardware: the same code is compiled for the STM32 and for the host tests.
 */
#ifndef IQSTREAM_SRC_ESP_LINK_H
#define IQSTREAM_SRC_ESP_LINK_H

#include <stddef.h>
#include <stdint.h>

#include "../protocol/esp_link.h"

typedef struct {
    uint16_t seq;
    uint8_t flags;
    uint8_t ctl_len;
    uint8_t ctl[ESP_LINK_CTL_BYTES];
    int16_t pcm[ESP_LINK_FRAMES * 2]; /* interleaved left, right */
} esp_link_frame_t;

enum {
    ESP_LINK_OK = 0,
    ESP_LINK_ERR_MAGIC = -1,
    ESP_LINK_ERR_CRC = -2,
    ESP_LINK_ERR_CTL = -3,
};

/* CRC-16/CCITT-FALSE, continuing from `crc` (start with 0xFFFF). */
uint16_t esp_link_crc16(const uint8_t *data, size_t len, uint16_t crc);

/* Writes one frame. ctl may be NULL when ctl_len is 0; ctl_len is clipped to ESP_LINK_CTL_BYTES. */
void esp_link_encode(uint8_t out[ESP_LINK_FRAME_BYTES], uint16_t seq, uint8_t flags,
                     const uint8_t *ctl, size_t ctl_len, const int16_t *pcm);

/* Checks magic, control length and CRC, then unpacks the frame. Returns ESP_LINK_OK or an ESP_LINK_ERR_*. */
int esp_link_decode(const uint8_t in[ESP_LINK_FRAME_BYTES], esp_link_frame_t *frame);

#endif
