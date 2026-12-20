/*
 * ThreadX start-up: memory pools, the USB threads and the two DMA links.
 * tx_application_define runs once when the kernel starts.
 */
#include "tx_api.h"

#include "app_config.h"
#include "linein.h"
#include "spi_link.h"
#include "streams.h"
#include "usb_app.h"

static UCHAR s_tx_pool_mem[APP_TX_POOL_BYTES] __attribute__((aligned(8)));
static TX_BYTE_POOL s_tx_pool;

static void fail_halt(void)
{
    for (;;) {
    }
}

VOID tx_application_define(VOID *first_unused_memory)
{
    (void)first_unused_memory;

    if (tx_byte_pool_create(&s_tx_pool, "app pool", s_tx_pool_mem, APP_TX_POOL_BYTES) != TX_SUCCESS) {
        fail_halt();
    }
    if (usb_app_init() != UX_SUCCESS) {
        fail_halt();
    }
    if (usb_app_threads_create(&s_tx_pool) != TX_SUCCESS) {
        fail_halt();
    }

    /* The DMA links start now: their handlers only touch the FIFOs and the rings. */
    spi_link_start();
    linein_start();
    usb_app_start();
}
