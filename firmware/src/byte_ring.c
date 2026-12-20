#include "byte_ring.h"

void ring_init(byte_ring *r, uint8_t *mem, uint32_t size)
{
    r->mem = mem;
    r->size = size;
    r->head = r->tail = r->count = 0;
}

uint32_t ring_fill(const byte_ring *r) { return r->count; }

uint32_t ring_free(const byte_ring *r) { return r->size - r->count; }

uint32_t ring_put(byte_ring *r, const uint8_t *data, uint32_t n)
{
    uint32_t room = ring_free(r);
    if (n > room)
        n = room;
    for (uint32_t i = 0; i < n; i++) {
        r->mem[r->head] = data[i];
        r->head = r->head + 1 == r->size ? 0 : r->head + 1;
    }
    r->count += n;
    return n;
}

int ring_get(byte_ring *r)
{
    if (!r->count)
        return -1;
    int byte = r->mem[r->tail];
    r->tail = r->tail + 1 == r->size ? 0 : r->tail + 1;
    r->count--;
    return byte;
}
