/*
 * Host test for src/byte_ring.c: random puts and gets against a plain array model,
 * including wrap-around, partial puts when full, and empty reads.
 * Built and run by `make -C firmware host-tests`.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "byte_ring.h"

#define CAP 37 /* not a power of two, so the wrap-around is exercised */

static uint32_t seed = 2026;
static uint32_t rnd(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

int main(void)
{
    uint8_t mem[CAP];
    byte_ring r;
    ring_init(&r, mem, CAP);

    uint8_t model[CAP];
    uint32_t model_count = 0, model_head = 0, model_tail = 0;
    unsigned failures = 0;
    unsigned long puts = 0, gets = 0;

    for (unsigned step = 0; step < 2000000; step++) {
        if (rnd() & 1) {
            uint8_t chunk[16];
            uint32_t n = rnd() % 17;
            for (uint32_t i = 0; i < n; i++)
                chunk[i] = (uint8_t)rnd();
            uint32_t want = n;
            if (want > CAP - model_count)
                want = CAP - model_count;
            for (uint32_t i = 0; i < want; i++) {
                model[model_head] = chunk[i];
                model_head = (model_head + 1) % CAP;
            }
            model_count += want;
            uint32_t got = ring_put(&r, chunk, n);
            puts += got;
            if (got != want) {
                failures++;
                printf("step %u: put %u, expected %u\n", step, got, want);
            }
        } else {
            int expect = -1;
            if (model_count) {
                expect = model[model_tail];
                model_tail = (model_tail + 1) % CAP;
                model_count--;
            }
            int got = ring_get(&r);
            if (got != expect) {
                failures++;
                printf("step %u: get %d, expected %d\n", step, got, expect);
            } else if (got >= 0) {
                gets++;
            }
        }
        if (ring_fill(&r) != model_count || ring_free(&r) != CAP - model_count) {
            failures++;
            printf("step %u: fill %u, expected %u\n", step, ring_fill(&r), model_count);
        }
        if (failures > 10)
            break;
    }

    if (failures) {
        printf("byte_ring: %u failures\n", failures);
        return 1;
    }
    printf("byte_ring: ok (%lu bytes put, %lu read back)\n", puts, gets);
    return 0;
}
