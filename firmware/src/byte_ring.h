/*
 * Byte ring buffer for the serial links (single producer, single consumer,
 * both on core 0). Used by the ESP32 UART link (firmware/esp32/uart_serial.c);
 * has no hardware dependency, so it is tested on the host
 * (firmware/tools/byte_ring_selftest.c, `make -C firmware host-tests`).
 */
#ifndef ESPDR_BYTE_RING_H
#define ESPDR_BYTE_RING_H

#include <stdint.h>

typedef struct {
    uint8_t *mem;
    uint32_t size;  /* capacity in bytes */
    uint32_t head;  /* next index to write */
    uint32_t tail;  /* next index to read */
    uint32_t count; /* bytes held */
} byte_ring;

void ring_init(byte_ring *r, uint8_t *mem, uint32_t size);
uint32_t ring_fill(const byte_ring *r);
uint32_t ring_free(const byte_ring *r);
/* Copies as many of the n bytes as fit; returns how many were copied. */
uint32_t ring_put(byte_ring *r, const uint8_t *data, uint32_t n);
/* Next byte, or -1 when empty. */
int ring_get(byte_ring *r);

#endif
