/*
 * Host check of the STM32H503 USB descriptors: walks the configuration, checks
 * the lengths the descriptors declare and the values the ESP32 side relies on.
 */
#include <stdio.h>
#include <string.h>

#include "usb_desc.h"

static int failures;

#define CHECK(cond, ...)                                              \
    do {                                                              \
        if (!(cond)) {                                                \
            failures++;                                               \
            fprintf(stderr, "FAIL line %d: ", __LINE__);              \
            fprintf(stderr, __VA_ARGS__);                             \
            fprintf(stderr, "\n");                                    \
        }                                                             \
    } while (0)

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

int main(void)
{
    const uint8_t *cfg = usb_desc_config;
    uint32_t len = usb_desc_config_len;

    CHECK(len == 174, "configuration is %u bytes", len);
    CHECK(le16(cfg + 2) == len, "wTotalLength %u, array %u", le16(cfg + 2), len);
    CHECK(cfg[1] == 0x02 && cfg[4] == 4, "configuration header / 4 interfaces");

    /* Walk the descriptors: every bLength must be non-zero and the walk must end exactly at the end. */
    uint32_t pos = 0;
    int iso_packet_ok = 0, rate_ok = 0, cdc_ok = 0, audio_eps = 0;
    uint8_t ep_addrs[8];
    int nep = 0;
    while (pos < len) {
        uint8_t bl = cfg[pos];
        CHECK(bl >= 2 && pos + bl <= len, "bad bLength %u at %u", bl, pos);
        if (bl < 2 || pos + bl > len) {
            break;
        }
        if (cfg[pos + 1] == 0x05) { /* endpoint */
            CHECK(nep < 8, "too many endpoints");
            ep_addrs[nep++] = cfg[pos + 2];
            if (cfg[pos + 2] == USB_EP_AUDIO_IN) {
                audio_eps++;
                iso_packet_ok = le16(cfg + pos + 4) == USB_AUDIO_PACKET_BYTES &&
                                (cfg[pos + 3] & 3) == 1; /* isochronous */
            }
        }
        if (cfg[pos + 1] == 0x24 && cfg[pos + 2] == 0x02 && cfg[pos + 3] == 0x01 && bl == 11) {
            /* Format type I: 2 channels, 2 bytes per subframe, 16 bit, one rate. */
            uint32_t rate = cfg[pos + 8] | (cfg[pos + 9] << 8) | (cfg[pos + 10] << 16);
            rate_ok = cfg[pos + 4] == 2 && cfg[pos + 5] == 2 && cfg[pos + 6] == 16 && cfg[pos + 7] == 1 &&
                      rate == USB_AUDIO_RATE_HZ;
            CHECK(rate_ok, "format descriptor: rate %u", rate);
        }
        if (cfg[pos + 1] == 0x04 && cfg[pos + 5] == 0x02 && cfg[pos + 6] == 0x02) {
            cdc_ok = cfg[pos + 2] == USB_IF_CDC_COMM;
        }
        pos += bl;
    }
    CHECK(pos == len, "walk ended at %u, configuration is %u", pos, len);
    CHECK(iso_packet_ok, "isochronous IN packet size or type");
    CHECK(rate_ok, "audio format not found");
    CHECK(cdc_ok, "CDC communication interface not found");
    CHECK(audio_eps == 1, "audio IN endpoint count %d", audio_eps);
    CHECK(nep == 4, "endpoint count %d", nep);
    for (int i = 0; i < nep; i++) {
        for (int j = i + 1; j < nep; j++) {
            CHECK(ep_addrs[i] != ep_addrs[j], "duplicate endpoint address 0x%02x", ep_addrs[i]);
        }
    }

    /* 125 kHz x 4 bytes per frame = 500 bytes per 1 ms: the iso packet size must match exactly. */
    CHECK(USB_AUDIO_PACKET_BYTES == USB_AUDIO_RATE_HZ / 1000 * 4, "packet size does not match the rate");

    /* Framework = device (18) + configuration. */
    CHECK(usb_desc_fs_framework_len == 18 + len, "framework length %u", usb_desc_fs_framework_len);
    CHECK(memcmp(usb_desc_fs_framework + 18, cfg, len) == 0, "framework does not contain the configuration");
    CHECK(usb_desc_fs_framework[0] == 18 && usb_desc_fs_framework[1] == 1, "device descriptor header");
    CHECK(le16(usb_desc_fs_framework + 8) == USB_DESC_VID && le16(usb_desc_fs_framework + 10) == USB_DESC_PID,
          "vendor / product id");

    /* Strings: language list, then three UTF-16 strings. */
    uint8_t strs[256];
    uint32_t n = usb_desc_strings(strs, sizeof strs);
    CHECK(n == usb_desc_strings(NULL, 0), "string length with and without buffer");
    CHECK(strs[0] == 4 && strs[1] == 3 && le16(strs + 2) == 0x0409, "language list");
    uint32_t p = 4;
    int count = 0;
    while (p < n) {
        CHECK(strs[p + 1] == 3 && (strs[p] & 1) == 0, "string header at %u", p);
        p += strs[p];
        count++;
    }
    CHECK(p == n && count == 3, "string count %d", count);

    if (failures) {
        fprintf(stderr, "usb_desc_selftest: %d failure(s)\n", failures);
        return 1;
    }
    printf("usb_desc_selftest ok (configuration %u bytes, strings %u bytes)\n", len, n);
    return 0;
}
