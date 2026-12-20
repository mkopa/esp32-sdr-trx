/*
 * SPI1 slave, full duplex, GPDMA. See spi_link.h.
 *
 * Frame timing: the ESP32 clocks one 1048-byte frame per 2.048 ms (about 4.1 Mbit/s),
 * and the gap between frames is set by the ESP32. The end-of-transfer handler (SPI1
 * interrupt) must re-arm the DMA before the next frame's first byte, so it does the
 * whole job itself and calls no ThreadX service. The gap is not measured yet.
 */
#include <string.h>

#include "spi_link.h"

#include "app_config.h"
#include "esp_link.h"
#include "stm32h5xx_hal.h"
#include "streams.h"

/* Pins: see board.h. */
#define SPI_LINK_GPIO_AF 5

static SPI_HandleTypeDef s_spi;
static DMA_HandleTypeDef s_dma_rx;
static DMA_HandleTypeDef s_dma_tx;

/* DMA buffers. The H503 has no data cache, so no cache maintenance is needed. */
static uint8_t s_rx[ESP_LINK_FRAME_BYTES] __attribute__((aligned(4)));
static uint8_t s_tx[ESP_LINK_FRAME_BYTES] __attribute__((aligned(4)));
static esp_link_frame_t s_frame;
static int16_t s_silence[ESP_LINK_FRAMES * 2];

static uint16_t s_tx_seq;
static uint16_t s_expect_seq;
static int s_synced;
static uint32_t s_linein_overruns_seen;

static volatile uint32_t s_frames;
static volatile uint32_t s_bad_frames;
static volatile uint32_t s_lost_frames;
static volatile uint32_t s_hal_errors;
static volatile uint32_t s_linein_short;

/* Gaps of more than this many frames are not filled with silence: the stream has restarted. */
#define SPI_LINK_MAX_SILENCE_FRAMES 4

static void arm(void)
{
    if (HAL_SPI_TransmitReceive_DMA(&s_spi, s_tx, s_rx, ESP_LINK_FRAME_BYTES) != HAL_OK) {
        s_hal_errors++;
    }
}

/* Builds the reply frame for the next transfer. Runs in the DMA completion handler. */
static void build_reply(void)
{
    uint8_t ctl[ESP_LINK_CTL_BYTES];
    size_t nctl = 0;
    while (nctl < ESP_LINK_CTL_BYTES) {
        int c = ring_get(&g_ctl_to_esp);
        if (c < 0) {
            break;
        }
        ctl[nctl++] = (uint8_t)c;
    }

    int16_t lr[ESP_LINK_FRAMES * 2];
    uint32_t got = sf_read(&g_linein_fifo, lr, ESP_LINK_FRAMES);
    uint8_t flags = 0;
    if (got < ESP_LINK_FRAMES) {
        flags |= ESP_LINK_F_UNDERRUN;
        s_linein_short++;
    }
    uint32_t overruns = g_linein_fifo.overruns;
    if (overruns != s_linein_overruns_seen) {
        flags |= ESP_LINK_F_OVERRUN;
        s_linein_overruns_seen = overruns;
    }
    esp_link_encode(s_tx, s_tx_seq++, flags, ctl, nctl, lr);
}

/* The ESP32 frame that just arrived has been received into s_rx. */
static void on_frame_received(void)
{
    s_frames++;
    if (esp_link_decode(s_rx, &s_frame) != ESP_LINK_OK) {
        s_bad_frames++;
    } else {
        uint16_t gap = (uint16_t)(s_frame.seq - s_expect_seq);
        if (s_synced && gap >= 0x8000u) {
            /* A repeated or older frame (sequence behind the expected one): drop it. */
            s_bad_frames++;
        } else {
            if (s_synced) {
                if (gap > 0 && gap <= SPI_LINK_MAX_SILENCE_FRAMES) {
                    /* Keep the time base: a lost frame is replaced by silence of its length. */
                    s_lost_frames += gap;
                    for (uint16_t g = 0; g < gap; g++) {
                        sf_write(&g_iq_fifo, s_silence, ESP_LINK_FRAMES);
                    }
                } else if (gap > SPI_LINK_MAX_SILENCE_FRAMES) {
                    s_lost_frames += gap; /* restart of the stream: no silence inserted */
                }
            }
            s_synced = 1;
            s_expect_seq = (uint16_t)(s_frame.seq + 1);
            sf_write(&g_iq_fifo, s_frame.pcm, ESP_LINK_FRAMES);
            if (s_frame.ctl_len) {
                ring_put(&g_ctl_to_host, s_frame.ctl, s_frame.ctl_len);
            }
        }
    }
    build_reply();
    arm();
}

void spi_link_init(void)
{
    memset(s_silence, 0, sizeof s_silence);
    memset(s_rx, 0, sizeof s_rx);
    esp_link_encode(s_tx, 0, ESP_LINK_F_UNDERRUN, NULL, 0, s_silence);

    __HAL_RCC_SPI1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef g = {0};
    g.Pin = GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = SPI_LINK_GPIO_AF;
    HAL_GPIO_Init(GPIOA, &g);

    s_spi.Instance = SPI1;
    s_spi.Init.Mode = SPI_MODE_SLAVE;
    s_spi.Init.Direction = SPI_DIRECTION_2LINES;
    s_spi.Init.DataSize = SPI_DATASIZE_8BIT;
    s_spi.Init.CLKPolarity = SPI_POLARITY_LOW;  /* mode 0: the ESP32 side must match */
    s_spi.Init.CLKPhase = SPI_PHASE_1EDGE;
    s_spi.Init.NSS = SPI_NSS_HARD_INPUT;
    s_spi.Init.FirstBit = SPI_FIRSTBIT_MSB;
    s_spi.Init.TIMode = SPI_TIMODE_DISABLE;
    s_spi.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    s_spi.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    s_spi.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
    s_spi.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
    s_spi.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
    s_spi.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
    s_spi.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
    s_spi.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_DISABLE;
    s_spi.Init.IOSwap = SPI_IO_SWAP_DISABLE;
    if (HAL_SPI_Init(&s_spi) != HAL_OK) {
        s_hal_errors++;
        return;
    }

    /* Frame callbacks run from the SPI1 interrupt (end of transfer), see HAL_SPI_IRQHandler. */
    HAL_NVIC_SetPriority(SPI1_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(SPI1_IRQn);

    __HAL_RCC_GPDMA1_CLK_ENABLE();
    s_dma_rx.Instance = GPDMA1_Channel0;
    s_dma_rx.Init.Request = GPDMA1_REQUEST_SPI1_RX;
    s_dma_rx.Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
    s_dma_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
    s_dma_rx.Init.SrcInc = DMA_SINC_FIXED;
    s_dma_rx.Init.DestInc = DMA_DINC_INCREMENTED;
    s_dma_rx.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_BYTE;
    s_dma_rx.Init.DestDataWidth = DMA_DEST_DATAWIDTH_BYTE;
    s_dma_rx.Init.Priority = DMA_HIGH_PRIORITY;
    s_dma_rx.Init.SrcBurstLength = 1;
    s_dma_rx.Init.DestBurstLength = 1;
    s_dma_rx.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT1;
    s_dma_rx.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
    s_dma_rx.Init.Mode = DMA_NORMAL;
    if (HAL_DMA_Init(&s_dma_rx) != HAL_OK) {
        s_hal_errors++;
        return;
    }
    __HAL_LINKDMA(&s_spi, hdmarx, s_dma_rx);

    s_dma_tx.Instance = GPDMA1_Channel1;
    s_dma_tx.Init = s_dma_rx.Init; /* the configuration only; the handle state stays its own */
    s_dma_tx.Init.Request = GPDMA1_REQUEST_SPI1_TX;
    s_dma_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
    s_dma_tx.Init.SrcInc = DMA_SINC_INCREMENTED;
    s_dma_tx.Init.DestInc = DMA_DINC_FIXED;
    if (HAL_DMA_Init(&s_dma_tx) != HAL_OK) {
        s_hal_errors++;
        return;
    }
    __HAL_LINKDMA(&s_spi, hdmatx, s_dma_tx);
}

void spi_link_start(void)
{
    arm();
}

void spi_link_stats(spi_link_stats_t *out)
{
    out->frames = s_frames;
    out->bad_frames = s_bad_frames;
    out->lost_frames = s_lost_frames;
    out->hal_errors = s_hal_errors;
    out->linein_short = s_linein_short;
}

/* HAL callbacks. */
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h)
{
    if (h == &s_spi) {
        on_frame_received();
    }
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h)
{
    if (h == &s_spi) {
        /* Overrun or mode fault: the frame is lost. Restart the transfer at the next frame. */
        s_hal_errors++;
        HAL_SPI_DMAStop(&s_spi);
        arm();
    }
}

void spi_link_dma_rx_irq(void)
{
    HAL_DMA_IRQHandler(&s_dma_rx);
}

void spi_link_dma_tx_irq(void)
{
    HAL_DMA_IRQHandler(&s_dma_tx);
}

void spi_link_irq(void)
{
    HAL_SPI_IRQHandler(&s_spi);
}
