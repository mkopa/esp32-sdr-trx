/*
 * ESP32 (classic, WROOM-32) link to the host: the control protocol and the
 * sample stream over UART2, on GPIO16 (RX) and GPIO17 (TX), at 5 Mbaud 8N1.
 * A converter (an STM32 with a USB CDC port, which the PC sees as ttyACM0)
 * is wired to those two pins and carries the bytes to the PC.
 *
 * UART0 (the board's own USB-UART bridge, CH341) stays free for loading the
 * image and for the boot log; the link does not use it.
 *
 * It provides the four calls that firmware/src/platform.c implements over USB
 * on the S3, with the same meaning: serial_write, serial_try_write,
 * serial_rx_pending, serial_read. All of them run on core 0 only.
 *
 * Rate: 8N1 is 10 bits per byte, so 5 Mbaud moves 500 kB/s. The stream's cs8
 * format needs 2 bytes per sample, so this carries 250 ksps (the S3's R2=4 rate)
 * and nothing faster; cs16 is 125 ksps. 5 Mbaud is the ESP32's maximum
 * (SOC_UART_BITRATE_MAX). The converter must accept that rate.
 *
 * STATUS: NOT TESTED ON HARDWARE. Register names, bit positions and the pin and
 * clock sequence follow ESP-IDF v5.5.5 (driver/uart, esp_driver_gpio and hal
 * for the classic chip). They are only syntax-checked: `make -f checks.mk esp32-check`.
 * The transmit side is polled and needs service() at least every 256 us while
 * bytes are queued (see docs/esp32-wroom32.md).
 */
#include <stddef.h>
#include <stdint.h>

#include "byte_ring.h"

/* The only hardware access is in the hw_* functions below. The host test
 * (firmware/tools/uart_serial_selftest.c) defines UART_SIM and supplies its own. */
#define UART_LINK_NO 2
#define UART_BAUD_DEFAULT 5000000u
/* The ESP32's APB clock. The UART divider is APB / baud (integer part only). */
#define APB_CLK_HZ 80000000u

#ifdef UART_SIM
/* Field positions from ESP-IDF v5.5.5, soc/esp32/register/soc/uart_reg.h. */
#define UART_BIT_NUM_S 2
#define UART_BIT_NUM_M (3u << 2)
#define UART_STOP_BIT_NUM_S 4
#define UART_STOP_BIT_NUM_M (3u << 4)
#define UART_PARITY_EN (1u << 1)
#define UART_RXFIFO_RST (1u << 17)
#define UART_TXFIFO_RST (1u << 18)
#define UART_CLKDIV 0x000FFFFFu
static void hw_bring_up(void) {}
#else
#include "soc/dport_reg.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/io_mux_reg.h"
#include "soc/uart_reg.h"

#define REG(address) (*(volatile uint32_t *)(address))

#if UART_LINK_NO != 2
#error "only UART2 is wired up in this file (its clock bit, reset bit and pins are set below)"
#endif

/* Clock and reset of the UART block, pins through IO_MUX: the same steps as ESP-IDF's
 * uart_module_enable() and uart_iomux_pin set-up for UART2's default pins. */
static void hw_bring_up(void)
{
    REG(DPORT_PERIP_CLK_EN_REG) |= DPORT_UART2_CLK_EN;
    REG(DPORT_PERIP_RST_EN_REG) |= DPORT_UART2_RST;
    REG(DPORT_PERIP_RST_EN_REG) &= ~DPORT_UART2_RST;

    /* TX on GPIO17: IO_MUX function U2TXD; the UART enables the pad's output. */
    PIN_FUNC_SELECT(PERIPHS_IO_MUX_GPIO17_U, FUNC_GPIO17_U2TXD);
    /* RX on GPIO16: the UART's input signal comes from the pad, not the GPIO matrix. */
    REG(GPIO_FUNC0_IN_SEL_CFG_REG + 4 * U2RXD_IN_IDX) &= ~GPIO_SIG0_IN_SEL_M;
    PIN_INPUT_ENABLE(PERIPHS_IO_MUX_GPIO16_U);
    PIN_FUNC_SELECT(PERIPHS_IO_MUX_GPIO16_U, FUNC_GPIO16_U2RXD);
}

static inline uint32_t hw_tx_count(void)
{
    return (REG(UART_STATUS_REG(UART_LINK_NO)) & UART_TXFIFO_CNT_M) >> UART_TXFIFO_CNT_S;
}
static inline uint32_t hw_rx_count(void)
{
    return (REG(UART_STATUS_REG(UART_LINK_NO)) & UART_RXFIFO_CNT_M) >> UART_RXFIFO_CNT_S;
}
static inline void hw_put(uint8_t byte) { REG(UART_FIFO_REG(UART_LINK_NO)) = byte; }
static inline uint8_t hw_get(void) { return REG(UART_FIFO_REG(UART_LINK_NO)) & 0xFF; }
static inline void hw_set_divider(uint32_t div) { REG(UART_CLKDIV_REG(UART_LINK_NO)) = div & UART_CLKDIV; }
static inline uint32_t hw_conf(void) { return REG(UART_CONF0_REG(UART_LINK_NO)); }
static inline void hw_set_conf(uint32_t value) { REG(UART_CONF0_REG(UART_LINK_NO)) = value; }
#endif

#define UART_HW_FIFO_BYTES 128u

/* serial_write() gives up after this many passes without any progress (about 50 ms at 240 MHz). */
#define WRITE_SPIN_LIMIT 2000000u

#define TX_BYTES 2048u
#define RX_BYTES 1024u

static uint8_t tx_mem[TX_BYTES];
static uint8_t rx_mem[RX_BYTES];
static byte_ring tx, rx;

/* Moves bytes between the rings and the hardware FIFOs. Polled: at 5 Mbaud the
 * 128-byte TX FIFO lasts 256 us, so this must run at least that often while
 * bytes are queued. stream_pump() and serial_rx_pending() call it. */
static void service(void)
{
    while (ring_fill(&tx) && hw_tx_count() < UART_HW_FIFO_BYTES) {
        uint8_t byte = (uint8_t)ring_get(&tx);
        hw_put(byte);
    }
    while (hw_rx_count() && ring_free(&rx)) {
        uint8_t byte = hw_get();
        ring_put(&rx, &byte, 1);
    }
}

/* Brings UART2 up at `baud` (0: the default, 5 Mbaud) with 8N1 and empty FIFOs. Call once, before the first serial_* call. */
void uart_serial_init(uint32_t baud)
{
    ring_init(&tx, tx_mem, TX_BYTES);
    ring_init(&rx, rx_mem, RX_BYTES);
    if (!baud)
        baud = UART_BAUD_DEFAULT;

    hw_bring_up();
    hw_set_divider(APB_CLK_HZ / baud);

    uint32_t conf = hw_conf();
    conf &= ~(UART_BIT_NUM_M | UART_STOP_BIT_NUM_M | UART_PARITY_EN);
    conf |= (3u << UART_BIT_NUM_S) | (1u << UART_STOP_BIT_NUM_S); /* 8 data bits, 1 stop bit, no parity */
    hw_set_conf(conf | UART_RXFIFO_RST | UART_TXFIFO_RST);
    hw_set_conf(conf);
}

/* Writes all of `size` bytes. Bytes that do not fit in the ring within the spin limit are dropped. */
void serial_write(const void *data, size_t size)
{
    const uint8_t *p = data;
    uint32_t spins = 0;
    while (size) {
        uint32_t done = ring_put(&tx, p, size > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)size);
        p += done;
        size -= done;
        service();
        if (size && ++spins > WRITE_SPIN_LIMIT)
            return;
    }
}

/* Writes all of `size` bytes or none (returns false if the ring has no room for them). Never waits. */
int serial_try_write(const void *data, size_t size)
{
    if (size > ring_free(&tx))
        return 0;
    ring_put(&tx, (const uint8_t *)data, (uint32_t)size);
    service();
    return 1;
}

int serial_rx_pending(void)
{
    service();
    return ring_fill(&rx) != 0;
}

/* Next received byte, or -1. */
int serial_read(void)
{
    if (!serial_rx_pending())
        return -1;
    return ring_get(&rx);
}
