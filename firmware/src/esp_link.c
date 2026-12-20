/*
 * Frame coding for the ESP32 <-> STM32H503 SPI link. See protocol/esp_link.h.
 */
#include <string.h>

#include "esp_link.h"

uint16_t esp_link_crc16(const uint8_t *data, size_t len, uint16_t crc)
{
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

/* The CRC covers everything but its own two bytes (6 and 7). */
static uint16_t frame_crc(const uint8_t *frame)
{
    uint16_t crc = esp_link_crc16(frame, 6, 0xFFFFu);
    return esp_link_crc16(frame + ESP_LINK_HDR_BYTES, ESP_LINK_FRAME_BYTES - ESP_LINK_HDR_BYTES, crc);
}

void esp_link_encode(uint8_t out[ESP_LINK_FRAME_BYTES], uint16_t seq, uint8_t flags,
                     const uint8_t *ctl, size_t ctl_len, const int16_t *pcm)
{
    if (ctl_len > ESP_LINK_CTL_BYTES) {
        ctl_len = ESP_LINK_CTL_BYTES;
    }
    memset(out, 0, ESP_LINK_FRAME_BYTES);
    out[0] = ESP_LINK_MAGIC0;
    out[1] = ESP_LINK_MAGIC1;
    out[2] = (uint8_t)(seq & 0xFF);
    out[3] = (uint8_t)(seq >> 8);
    out[4] = flags;
    out[5] = (uint8_t)ctl_len;
    if (ctl_len > 0) {
        memcpy(out + ESP_LINK_HDR_BYTES, ctl, ctl_len);
    }
    uint8_t *payload = out + ESP_LINK_HDR_BYTES + ESP_LINK_CTL_BYTES;
    for (size_t i = 0; i < ESP_LINK_FRAMES * 2; i++) {
        uint16_t v = (uint16_t)pcm[i];
        payload[2 * i] = (uint8_t)(v & 0xFF);
        payload[2 * i + 1] = (uint8_t)(v >> 8);
    }
    uint16_t crc = frame_crc(out);
    out[6] = (uint8_t)(crc & 0xFF);
    out[7] = (uint8_t)(crc >> 8);
}

int esp_link_decode(const uint8_t in[ESP_LINK_FRAME_BYTES], esp_link_frame_t *frame)
{
    if (in[0] != ESP_LINK_MAGIC0 || in[1] != ESP_LINK_MAGIC1) {
        return ESP_LINK_ERR_MAGIC;
    }
    if (in[5] > ESP_LINK_CTL_BYTES) {
        return ESP_LINK_ERR_CTL;
    }
    uint16_t want = (uint16_t)(in[6] | (in[7] << 8));
    if (frame_crc(in) != want) {
        return ESP_LINK_ERR_CRC;
    }
    frame->seq = (uint16_t)(in[2] | (in[3] << 8));
    frame->flags = in[4];
    frame->ctl_len = in[5];
    memcpy(frame->ctl, in + ESP_LINK_HDR_BYTES, ESP_LINK_CTL_BYTES);
    const uint8_t *payload = in + ESP_LINK_HDR_BYTES + ESP_LINK_CTL_BYTES;
    for (size_t i = 0; i < ESP_LINK_FRAMES * 2; i++) {
        frame->pcm[i] = (int16_t)(uint16_t)(payload[2 * i] | (payload[2 * i + 1] << 8));
    }
    return ESP_LINK_OK;
}
