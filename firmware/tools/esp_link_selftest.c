/*
 * Host test for the SPI link frame coding and the stereo sample FIFO.
 * Built and run by checks.mk (host-tests).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_link.h"
#include "sample_fifo.h"

static int failures;

#define CHECK(cond, ...)                                  \
    do {                                                  \
        if (!(cond)) {                                    \
            failures++;                                   \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
            fprintf(stderr, __VA_ARGS__);                 \
            fprintf(stderr, "\n");                        \
        }                                                 \
    } while (0)

static uint32_t rng_state = 0x12345678u;
static uint32_t rnd(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 8;
}

static void test_crc(void)
{
    /* CRC-16/CCITT-FALSE check value. */
    CHECK(esp_link_crc16((const uint8_t *)"123456789", 9, 0xFFFFu) == 0x29B1u, "crc check value");
}

static void test_frame_roundtrip(void)
{
    uint8_t wire[ESP_LINK_FRAME_BYTES];
    int16_t pcm[ESP_LINK_FRAMES * 2];
    uint8_t ctl[ESP_LINK_CTL_BYTES];
    esp_link_frame_t got;

    CHECK(ESP_LINK_FRAME_BYTES == 1048, "frame size changed: %d", ESP_LINK_FRAME_BYTES);

    for (int round = 0; round < 200; round++) {
        for (int i = 0; i < ESP_LINK_FRAMES * 2; i++) {
            pcm[i] = (int16_t)(rnd() & 0xFFFF);
        }
        size_t ctl_len = rnd() % (ESP_LINK_CTL_BYTES + 1);
        for (size_t i = 0; i < ESP_LINK_CTL_BYTES; i++) {
            ctl[i] = (uint8_t)rnd();
        }
        uint16_t seq = (uint16_t)rnd();
        uint8_t flags = (uint8_t)(rnd() & 3);
        esp_link_encode(wire, seq, flags, ctl, ctl_len, pcm);
        CHECK(wire[0] == ESP_LINK_MAGIC0 && wire[1] == ESP_LINK_MAGIC1, "magic");
        CHECK(esp_link_decode(wire, &got) == ESP_LINK_OK, "round %d: decode failed", round);
        CHECK(got.seq == seq, "seq");
        CHECK(got.flags == flags, "flags");
        CHECK(got.ctl_len == ctl_len, "ctl_len");
        CHECK(memcmp(got.ctl, ctl, ctl_len) == 0, "ctl bytes");
        for (size_t i = ctl_len; i < ESP_LINK_CTL_BYTES; i++) {
            CHECK(got.ctl[i] == 0, "ctl padding not zero");
        }
        CHECK(memcmp(got.pcm, pcm, sizeof pcm) == 0, "payload");
    }
}

static void test_payload_is_little_endian(void)
{
    int16_t pcm[ESP_LINK_FRAMES * 2] = {0};
    pcm[0] = (int16_t)0xFF01; /* -255: low byte 0x01, high byte 0xFF */
    pcm[1] = (int16_t)0x0080;
    uint8_t wire[ESP_LINK_FRAME_BYTES];
    esp_link_encode(wire, 0, 0, NULL, 0, pcm);
    const uint8_t *p = wire + ESP_LINK_HDR_BYTES + ESP_LINK_CTL_BYTES;
    CHECK(p[0] == 0x01 && p[1] == 0xFF, "left sample byte order");
    CHECK(p[2] == 0x80 && p[3] == 0x00, "right sample byte order");
}

static void test_damage_is_detected(void)
{
    uint8_t wire[ESP_LINK_FRAME_BYTES];
    int16_t pcm[ESP_LINK_FRAMES * 2];
    esp_link_frame_t got;
    for (int i = 0; i < ESP_LINK_FRAMES * 2; i++) {
        pcm[i] = (int16_t)i;
    }
    esp_link_encode(wire, 7, 0, NULL, 0, pcm);

    /* Every single-bit flip in the frame is caught: by the magic, the control length or the CRC. */
    for (size_t pos = 0; pos < ESP_LINK_FRAME_BYTES; pos++) {
        for (int bit = 0; bit < 8; bit++) {
            uint8_t bad[ESP_LINK_FRAME_BYTES];
            memcpy(bad, wire, sizeof bad);
            bad[pos] ^= (uint8_t)(1u << bit);
            CHECK(esp_link_decode(bad, &got) != ESP_LINK_OK, "undetected flip at byte %zu bit %d", pos, bit);
        }
    }
    /* A frame of noise is refused, not decoded. */
    for (size_t i = 0; i < ESP_LINK_FRAME_BYTES; i++) {
        wire[i] = (uint8_t)rnd();
    }
    CHECK(esp_link_decode(wire, &got) != ESP_LINK_OK, "noise accepted");
}

static void test_fifo_matches_model(void)
{
    enum { CAP = 64 };
    int16_t storage[2 * CAP];
    sample_fifo_t f;
    sf_init(&f, storage, CAP);

    /* Model: the samples the FIFO should hold, oldest first. */
    static int16_t model[4096][2];
    uint32_t m_head = 0, m_tail = 0; /* model holds [m_head, m_tail) */
    uint64_t dropped = 0, missing = 0;

    for (int step = 0; step < 20000; step++) {
        uint32_t n = rnd() % 40;
        if (rnd() & 1) {
            int16_t in[2 * 40];
            for (uint32_t i = 0; i < n; i++) {
                in[2 * i] = (int16_t)(rnd() & 0xFFFF);
                in[2 * i + 1] = (int16_t)(rnd() & 0xFFFF);
            }
            uint32_t room = CAP - (m_tail - m_head);
            uint32_t want = n < room ? n : room;
            uint32_t got = sf_write(&f, in, n);
            CHECK(got == want, "write stored %u, expected %u", got, want);
            for (uint32_t i = 0; i < got; i++) {
                model[(m_tail + i) % 4096][0] = in[2 * i];
                model[(m_tail + i) % 4096][1] = in[2 * i + 1];
            }
            m_tail += got;
            dropped += n - got;
        } else {
            int16_t out[2 * 40];
            memset(out, 0x5A, sizeof out);
            uint32_t avail = m_tail - m_head;
            uint32_t take = n < avail ? n : avail;
            uint32_t got = sf_read(&f, out, n);
            CHECK(got == take, "read returned %u, expected %u", got, take);
            for (uint32_t i = 0; i < take; i++) {
                CHECK(out[2 * i] == model[(m_head + i) % 4096][0] &&
                          out[2 * i + 1] == model[(m_head + i) % 4096][1],
                      "sample mismatch at step %d", step);
            }
            for (uint32_t i = take; i < n; i++) {
                CHECK(out[2 * i] == 0 && out[2 * i + 1] == 0, "missing frames are not silence");
            }
            m_head += take;
            missing += n - take;
        }
        CHECK(sf_level(&f) == m_tail - m_head, "level");
    }
    CHECK(f.overruns == dropped, "overrun count %u, expected %llu", f.overruns, (unsigned long long)dropped);
    CHECK(f.underruns == missing, "underrun count %u, expected %llu", f.underruns, (unsigned long long)missing);
}

int main(void)
{
    test_crc();
    test_frame_roundtrip();
    test_payload_is_little_endian();
    test_damage_is_detected();
    test_fifo_matches_model();
    if (failures) {
        fprintf(stderr, "esp_link_selftest: %d failure(s)\n", failures);
        return 1;
    }
    printf("esp_link_selftest ok\n");
    return 0;
}
