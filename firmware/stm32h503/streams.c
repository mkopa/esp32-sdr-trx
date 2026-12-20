/*
 * Storage for the shared queues. See streams.h.
 */
#include "streams.h"

#include "app_config.h"

static int16_t iq_storage[2 * APP_IQ_FIFO_FRAMES];
static int16_t linein_storage[2 * APP_LINEIN_FIFO_FRAMES];
static uint8_t ctl_to_esp_storage[APP_CTL_RING_BYTES];
static uint8_t ctl_to_host_storage[APP_CTL_RING_BYTES];

sample_fifo_t g_iq_fifo;
sample_fifo_t g_linein_fifo;
byte_ring g_ctl_to_esp;
byte_ring g_ctl_to_host;

void streams_init(void)
{
    sf_init(&g_iq_fifo, iq_storage, APP_IQ_FIFO_FRAMES);
    sf_init(&g_linein_fifo, linein_storage, APP_LINEIN_FIFO_FRAMES);
    ring_init(&g_ctl_to_esp, ctl_to_esp_storage, sizeof ctl_to_esp_storage);
    ring_init(&g_ctl_to_host, ctl_to_host_storage, sizeof ctl_to_host_storage);
}
