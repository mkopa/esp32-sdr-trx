/*
 * Line-in over I2S (SPI2, I2S master, receive, 16 bit, stereo). See linein.h.
 *
 * The codec must take the bit and frame clocks from this chip (slave mode). The
 * sample rate is ESP_LINK_SAMPLE_RATE_HZ, the same as the ESP32 frame rate.
 *
 * DMA: two buffers of one block each. The DMA fills one while the completion
 * callback moves the other one to the FIFO and arms the next buffer. Samples that
 * arrive while the DMA is not armed wait in the I2S receive FIFO. How long that
 * covers is not measured yet; check the overrun count on the board.
 */
#include "linein.h"

#include "app_config.h"
#include "stm32h5xx_hal.h"
#include "streams.h"

/* Pins: see board.h. */
#define LINEIN_GPIO_AF 5

#define BLOCK_FRAMES (APP_LINEIN_DMA_FRAMES / 2)
#define BLOCK_HALFWORDS (BLOCK_FRAMES * 2) /* one halfword per channel sample */

static I2S_HandleTypeDef s_i2s;
static DMA_HandleTypeDef s_dma;

static uint16_t s_block[2][BLOCK_HALFWORDS] __attribute__((aligned(4)));
static unsigned s_armed; /* index of the buffer the DMA is filling */

static void arm(unsigned index)
{
    s_armed = index;
    if (HAL_I2S_Receive_DMA(&s_i2s, s_block[index], BLOCK_HALFWORDS) != HAL_OK) {
        /* Nothing sensible to do in the handler: the next callback will not come.
         * The stream is restarted from linein_start() after a reset. */
    }
}

void linein_init(void)
{
    __HAL_RCC_SPI2_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitTypeDef g = {0};
    g.Pin = GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14;
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = LINEIN_GPIO_AF;
    HAL_GPIO_Init(GPIOB, &g);

    s_i2s.Instance = SPI2;
    s_i2s.Init.Mode = I2S_MODE_MASTER_RX;
    s_i2s.Init.Standard = I2S_STANDARD_PHILIPS;
    s_i2s.Init.DataFormat = I2S_DATAFORMAT_16B;
    s_i2s.Init.MCLKOutput = I2S_MCLKOUTPUT_DISABLE;
    s_i2s.Init.AudioFreq = ESP_LINK_SAMPLE_RATE_HZ;
    s_i2s.Init.CPOL = I2S_CPOL_LOW;
    if (HAL_I2S_Init(&s_i2s) != HAL_OK) {
        return;
    }

    __HAL_RCC_GPDMA1_CLK_ENABLE();
    s_dma.Instance = GPDMA1_Channel2;
    s_dma.Init.Request = GPDMA1_REQUEST_SPI2_RX;
    s_dma.Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
    s_dma.Init.Direction = DMA_PERIPH_TO_MEMORY;
    s_dma.Init.SrcInc = DMA_SINC_FIXED;
    s_dma.Init.DestInc = DMA_DINC_INCREMENTED;
    s_dma.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_HALFWORD;
    s_dma.Init.DestDataWidth = DMA_DEST_DATAWIDTH_HALFWORD;
    s_dma.Init.Priority = DMA_HIGH_PRIORITY;
    s_dma.Init.SrcBurstLength = 1;
    s_dma.Init.DestBurstLength = 1;
    s_dma.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT1;
    s_dma.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER; /* one callback per block */
    s_dma.Init.Mode = DMA_NORMAL;
    if (HAL_DMA_Init(&s_dma) != HAL_OK) {
        return;
    }
    __HAL_LINKDMA(&s_i2s, hdmarx, s_dma);
}

void linein_start(void)
{
    arm(0);
}

/* A block has been received: arm the other buffer first, then move the finished block on. */
void HAL_I2S_RxCpltCallback(I2S_HandleTypeDef *h)
{
    if (h != &s_i2s) {
        return;
    }
    unsigned done = s_armed;
    arm(done ^ 1u);
    sf_write(&g_linein_fifo, (const int16_t *)s_block[done], BLOCK_FRAMES);
}

void linein_dma_irq(void)
{
    HAL_DMA_IRQHandler(&s_dma);
}
