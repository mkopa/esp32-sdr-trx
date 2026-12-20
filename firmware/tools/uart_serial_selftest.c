/*
 * Host test for esp32/uart_serial.c. The UART is modelled here: a 128-byte TX
 * FIFO that the "wire" drains, a 128-byte RX FIFO that the test fills, the
 * divider and the configuration register. Checks: the 8N1 setting and the divider
 * at 5 Mbaud (default) and 2 Mbaud,
 * ordering and content in both directions, the refusal of serial_try_write when
 * the ring is full, serial_write giving up instead of hanging, and a random
 * two-way exchange against a model.
 * Run by `make -f checks.mk host-tests`.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define UART_SIM
#include "byte_ring.h"

/* ---- UART model (replaces the hw_* accessors of esp32/uart_serial.c) ---- */
#define FIFO 128u
static uint32_t sim_div, sim_conf, sim_rst_seen;
static uint8_t sim_txf[FIFO];
static uint32_t sim_txn;
static uint8_t sim_rxf[FIFO];
static uint32_t sim_rxn;
static uint32_t sim_tx_overflow, sim_rx_overflow;
#define WIRE_MAX (1u << 22)
static uint8_t sim_wire[WIRE_MAX];
static uint32_t sim_wire_n;

static uint32_t hw_tx_count(void) { return sim_txn; }
static uint32_t hw_rx_count(void) { return sim_rxn; }
static void hw_put(uint8_t byte)
{
    if (sim_txn == FIFO)
        sim_tx_overflow++;
    else
        sim_txf[sim_txn++] = byte;
}
static uint8_t hw_get(void)
{
    uint8_t byte = sim_rxf[0];
    memmove(sim_rxf, sim_rxf + 1, --sim_rxn);
    return byte;
}
static void hw_set_divider(uint32_t div) { sim_div = div; }
static uint32_t hw_conf(void) { return sim_conf; }
static void hw_set_conf(uint32_t value)
{
    if (value & ((1u << 17) | (1u << 18)))
        sim_rst_seen++;
    sim_conf = value;
}

#include "../esp32/uart_serial.c"

/* ---- wire: what the host sees, and what the host sends ---- */
static void wire_drain(unsigned max)
{
    while (max-- && sim_txn) {
        sim_wire[sim_wire_n++] = sim_txf[0];
        memmove(sim_txf, sim_txf + 1, --sim_txn);
    }
}
static unsigned wire_in(const uint8_t *data, unsigned n)
{
    if (sim_rxn + n > FIFO) {
        sim_rx_overflow++;
        return 0;
    }
    memcpy(sim_rxf + sim_rxn, data, n);
    sim_rxn += n;
    return n;
}

static uint32_t seed = 7;
static uint32_t rnd(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

static unsigned failures;
#define CHECK(cond, ...)                 \
    do {                                 \
        if (!(cond)) {                   \
            failures++;                  \
            printf(__VA_ARGS__);         \
            printf("\n");                \
        }                                \
    } while (0)

static void reset_model(void)
{
    memset(sim_txf, 0, sizeof sim_txf);
    sim_txn = sim_rxn = 0;
    sim_wire_n = 0;
    sim_tx_overflow = sim_rx_overflow = 0;
}

static void test_init(void)
{
    reset_model();
    sim_rst_seen = 0;
    uart_serial_init(0);
    CHECK(sim_div == 16, "default divider %u, expected 16 (80 MHz / 5 Mbaud)", sim_div);
    CHECK(((sim_conf >> 2) & 3) == 3, "data bits field %u, expected 3 (8 bits)", (sim_conf >> 2) & 3);
    CHECK(((sim_conf >> 4) & 3) == 1, "stop bits field %u, expected 1", (sim_conf >> 4) & 3);
    CHECK(!(sim_conf & (1u << 1)), "parity enabled");
    CHECK(!(sim_conf & ((1u << 17) | (1u << 18))), "FIFO reset bits left set");
    CHECK(sim_rst_seen == 1, "FIFO reset written %u times by one init, expected once", sim_rst_seen);
    uart_serial_init(2000000);
    CHECK(sim_div == 40, "2 Mbaud divider %u, expected 40", sim_div);
    uart_serial_init(1000000);
    CHECK(sim_div == 80, "1 Mbaud divider %u, expected 80", sim_div);
}

static void test_write_and_drain(void)
{
    reset_model();
    uart_serial_init(2000000);
    uint8_t data[300];
    for (unsigned i = 0; i < sizeof data; i++)
        data[i] = (uint8_t)(i * 7 + 3);
    serial_write(data, sizeof data); /* 300 bytes: 128 in the FIFO, the rest waits in the ring */
    CHECK(sim_txn == FIFO, "FIFO holds %u bytes after a 300-byte write", sim_txn);
    unsigned rounds = 0;
    while (sim_wire_n < sizeof data && rounds++ < 1000) {
        wire_drain(16);
        serial_rx_pending(); /* services the ring into the FIFO */
    }
    CHECK(sim_wire_n == sizeof data && !memcmp(sim_wire, data, sizeof data), "wire content differs (%u bytes)", sim_wire_n);
    CHECK(sim_tx_overflow == 0, "FIFO overflowed %u times", sim_tx_overflow);
}

static void test_try_write_refuses_when_full(void)
{
    reset_model();
    uart_serial_init(2000000);
    static uint8_t big[2048];
    memset(big, 0x55, sizeof big);
    CHECK(serial_try_write(big, sizeof big) == 1, "a write that fits the empty ring was refused");
    /* ring: 2048 bytes minus the 128 moved into the FIFO = 1920 queued, 128 free */
    CHECK(serial_try_write(big, 200) == 0, "a write larger than the free space was accepted");
    CHECK(serial_try_write(big, 128) == 1, "a write that exactly fits was refused");
    CHECK(serial_try_write(big, 1) == 0, "the ring should be full now");
}

static void test_write_gives_up(void)
{
    reset_model();
    uart_serial_init(2000000);
    static uint8_t big[4000];
    memset(big, 1, sizeof big);
    serial_write(big, sizeof big); /* nobody drains the wire: must return, dropping the rest */
    CHECK(sim_txn == FIFO, "FIFO holds %u", sim_txn);
}

static void test_read_order(void)
{
    reset_model();
    uart_serial_init(2000000);
    uint8_t in[100];
    for (unsigned i = 0; i < sizeof in; i++)
        in[i] = (uint8_t)(255 - i);
    CHECK(wire_in(in, 100) == 100, "rx fifo refused");
    CHECK(serial_rx_pending() == 1, "no byte pending after 100 arrived");
    for (unsigned i = 0; i < sizeof in; i++) {
        int b = serial_read();
        CHECK(b == in[i], "byte %u: %d, expected %u", i, b, in[i]);
        if (b != in[i])
            break;
    }
    CHECK(serial_read() == -1, "read past the end did not return -1");
    CHECK(serial_rx_pending() == 0, "pending after the end");
}

static void test_random_exchange(void)
{
    reset_model();
    uart_serial_init(2000000);
    static uint8_t expect_wire[WIRE_MAX], expect_rx[WIRE_MAX], sent_rx[WIRE_MAX];
    uint32_t expect_wire_n = 0, sent_rx_n = 0, got_rx_n = 0;
    for (unsigned step = 0; step < 300000; step++) {
        switch (rnd() % 4) {
        case 0: { /* host -> device, via the ring: a chunk the ring may refuse */
            uint8_t chunk[32];
            unsigned n = rnd() % 33;
            for (unsigned i = 0; i < n; i++)
                chunk[i] = (uint8_t)rnd();
            if (serial_try_write(chunk, n)) {
                memcpy(expect_wire + expect_wire_n, chunk, n);
                expect_wire_n += n;
            }
            break;
        }
        case 1: /* the wire takes some bytes out of the FIFO */
            wire_drain(rnd() % 40);
            break;
        case 2: { /* the host sends bytes; the device reads what is in the ring */
            uint8_t chunk[20];
            unsigned n = rnd() % 21;
            for (unsigned i = 0; i < n; i++)
                chunk[i] = (uint8_t)rnd();
            if (sim_rxn + n <= FIFO) {
                wire_in(chunk, n);
                memcpy(sent_rx + sent_rx_n, chunk, n);
                sent_rx_n += n;
            }
            break;
        }
        default: { /* device reads */
            int b;
            while ((b = serial_read()) >= 0)
                expect_rx[got_rx_n++] = (uint8_t)b;
            break;
        }
        }
        serial_rx_pending();
    }
    /* let everything settle */
    for (unsigned i = 0; i < 100000 && (sim_txn || ring_fill(&tx)); i++) {
        wire_drain(FIFO);
        serial_rx_pending();
    }
    int b;
    while ((b = serial_read()) >= 0)
        expect_rx[got_rx_n++] = (uint8_t)b;
    CHECK(sim_wire_n == expect_wire_n && !memcmp(sim_wire, expect_wire, expect_wire_n),
          "host received %u bytes, expected %u, or they differ", sim_wire_n, expect_wire_n);
    CHECK(got_rx_n == sent_rx_n && !memcmp(expect_rx, sent_rx, sent_rx_n),
          "device received %u bytes, expected %u, or they differ", got_rx_n, sent_rx_n);
    CHECK(sim_rx_overflow == 0, "model rx overflow %u (test bug)", sim_rx_overflow);
    printf("random exchange: %u bytes to the host, %u to the device\n", expect_wire_n, sent_rx_n);
}

int main(void)
{
    test_init();
    test_write_and_drain();
    test_try_write_refuses_when_full();
    test_write_gives_up();
    test_read_order();
    test_random_exchange();
    if (failures) {
        printf("uart_serial: %u failures\n", failures);
        return 1;
    }
    printf("uart_serial: ok\n");
    return 0;
}
