/*
 * USB device: USBX composite audio IN + CDC ACM on ThreadX. See usb_app.h.
 */
#include "usb_app.h"

#include <string.h>

#include "app_config.h"
#include "board.h"
#include "stm32h5xx_hal.h"
#include "streams.h"
#include "ux_dcd_stm32.h"
#include "usb_desc.h"
#include "ux_device_class_audio.h"
#include "ux_device_class_cdc_acm.h"
#include "ux_device_stack.h"

#define USB_PCD_IRQ_PRIORITY 7 /* ThreadX API calls from USBX: keep it below the DMA handlers' urgency */

static PCD_HandleTypeDef s_pcd;

static UX_DEVICE_CLASS_AUDIO *s_audio;
static UX_SLAVE_CLASS_CDC_ACM *s_cdc;

static UX_DEVICE_CLASS_AUDIO_PARAMETER s_audio_param;
static UX_DEVICE_CLASS_AUDIO_STREAM_PARAMETER s_audio_stream[1];
static UX_SLAVE_CLASS_CDC_ACM_PARAMETER s_cdc_param;

static uint8_t s_strings[128];
static uint32_t s_strings_len;

static TX_THREAD s_audio_thread, s_cdc_rx_thread, s_cdc_tx_thread;

/* ---------- HAL PCD hooks: clock, pins, interrupt ---------- */

void HAL_PCD_MspInit(PCD_HandleTypeDef *hpcd)
{
    if (hpcd->Instance != USB_DRD_FS) {
        return;
    }
    RCC_PeriphCLKInitTypeDef periph = {0};
    periph.PeriphClockSelection = RCC_PERIPHCLK_USB;
    periph.UsbClockSelection = RCC_USBCLKSOURCE_HSI48;
    HAL_RCCEx_PeriphCLKConfig(&periph);

    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef g = {0};
    g.Pin = GPIO_PIN_11 | GPIO_PIN_12; /* DM, DP */
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF10_USB;
    HAL_GPIO_Init(GPIOA, &g);

    __HAL_RCC_USB_CLK_ENABLE();
    HAL_NVIC_SetPriority(USB_DRD_FS_IRQn, USB_PCD_IRQ_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(USB_DRD_FS_IRQn);
}

void HAL_PCD_MspDeInit(PCD_HandleTypeDef *hpcd)
{
    if (hpcd->Instance == USB_DRD_FS) {
        HAL_NVIC_DisableIRQ(USB_DRD_FS_IRQn);
        __HAL_RCC_USB_CLK_DISABLE();
    }
}

/* ---------- class callbacks: keep the instance pointers ---------- */

static void audio_activate(VOID *instance)
{
    s_audio = (UX_DEVICE_CLASS_AUDIO *)instance;
}

static void audio_deactivate(VOID *instance)
{
    if (s_audio == (UX_DEVICE_CLASS_AUDIO *)instance) {
        s_audio = NULL;
    }
}

static void cdc_activate(VOID *instance)
{
    s_cdc = (UX_SLAVE_CLASS_CDC_ACM *)instance;
}

static void cdc_deactivate(VOID *instance)
{
    if (s_cdc == (UX_SLAVE_CLASS_CDC_ACM *)instance) {
        s_cdc = NULL;
    }
}

static void cdc_parameter_change(VOID *instance)
{
    (void)instance; /* line coding is not used: the link runs at its own rate */
}

/* ---------- USB init ---------- */

static UCHAR s_ux_mem[APP_UX_POOL_BYTES] __attribute__((aligned(8)));

UINT usb_app_init(void)
{
    if (ux_system_initialize(s_ux_mem, APP_UX_POOL_BYTES, UX_NULL, 0) != UX_SUCCESS) {
        return UX_ERROR;
    }

    s_strings_len = usb_desc_strings(s_strings, sizeof s_strings);

    /* Audio class: one streaming interface with one stream, isochronous IN. */
    s_audio_stream[0].ux_device_class_audio_stream_parameter_thread_stack_size = 1024;
    s_audio_stream[0].ux_device_class_audio_stream_parameter_thread_entry = ux_device_class_audio_write_thread_entry;
    s_audio_stream[0].ux_device_class_audio_stream_parameter_callbacks.ux_device_class_audio_stream_change = UX_NULL;
    s_audio_stream[0].ux_device_class_audio_stream_parameter_callbacks.ux_device_class_audio_stream_frame_done = UX_NULL;
    s_audio_stream[0].ux_device_class_audio_stream_parameter_max_frame_buffer_size = USB_AUDIO_PACKET_BYTES + 8;
    s_audio_stream[0].ux_device_class_audio_stream_parameter_max_frame_buffer_nb = 4; /* one packet per ms is consumed at once */

    s_audio_param.ux_device_class_audio_parameter_master_interface = USB_IF_AUDIO_CONTROL;
    s_audio_param.ux_device_class_audio_parameter_callbacks.ux_slave_class_audio_instance_activate = audio_activate;
    s_audio_param.ux_device_class_audio_parameter_callbacks.ux_slave_class_audio_instance_deactivate = audio_deactivate;
    s_audio_param.ux_device_class_audio_parameter_callbacks.ux_device_class_audio_control_process = UX_NULL;
    s_audio_param.ux_device_class_audio_parameter_callbacks.ux_device_class_audio_arg = UX_NULL;
    s_audio_param.ux_device_class_audio_parameter_streams_nb = 1;
    s_audio_param.ux_device_class_audio_parameter_streams = s_audio_stream;

    s_cdc_param.ux_slave_class_cdc_acm_instance_activate = cdc_activate;
    s_cdc_param.ux_slave_class_cdc_acm_instance_deactivate = cdc_deactivate;
    s_cdc_param.ux_slave_class_cdc_acm_parameter_change = cdc_parameter_change;

    if (ux_device_stack_initialize(UX_NULL, 0, (UCHAR *)usb_desc_fs_framework, usb_desc_fs_framework_len, s_strings,
                                   s_strings_len, s_strings, 4, UX_NULL) != UX_SUCCESS) {
        return UX_ERROR;
    }
    if (ux_device_stack_class_register(_ux_system_slave_class_audio_name, ux_device_class_audio_entry, 1,
                                       USB_IF_AUDIO_CONTROL, &s_audio_param) != UX_SUCCESS) {
        return UX_ERROR;
    }
    if (ux_device_stack_class_register(_ux_system_slave_class_cdc_acm_name, ux_device_class_cdc_acm_entry, 1,
                                       USB_IF_CDC_COMM, &s_cdc_param) != UX_SUCCESS) {
        return UX_ERROR;
    }

    /* Controller: USB_DRD_FS, 8 endpoints, full speed, embedded PHY. PMA layout below. */
    s_pcd.Instance = USB_DRD_FS;
    s_pcd.Init.dev_endpoints = 8;
    s_pcd.Init.speed = PCD_SPEED_FULL;
    s_pcd.Init.phy_itface = PCD_PHY_EMBEDDED;
    s_pcd.Init.Sof_enable = DISABLE;
    s_pcd.Init.low_power_enable = DISABLE;
    s_pcd.Init.lpm_enable = DISABLE;
    s_pcd.Init.battery_charging_enable = DISABLE;
    s_pcd.Init.vbus_sensing_enable = DISABLE;
    s_pcd.Init.bulk_doublebuffer_enable = DISABLE;
    s_pcd.Init.iso_singlebuffer_enable = DISABLE;
    if (HAL_PCD_Init(&s_pcd) != HAL_OK) {
        return UX_ERROR;
    }
    HAL_PCDEx_PMAConfig(&s_pcd, 0x00, PCD_SNG_BUF, 0x014);                   /* EP0 out, 64 */
    HAL_PCDEx_PMAConfig(&s_pcd, 0x80, PCD_SNG_BUF, 0x054);                   /* EP0 in, 64 */
    HAL_PCDEx_PMAConfig(&s_pcd, USB_EP_AUDIO_IN, PCD_SNG_BUF, 0x094);        /* audio, 512 */
    HAL_PCDEx_PMAConfig(&s_pcd, USB_EP_CDC_NOTIFY, PCD_SNG_BUF, 0x294);      /* notify, 16 */
    HAL_PCDEx_PMAConfig(&s_pcd, USB_EP_CDC_IN, PCD_SNG_BUF, 0x2A4);          /* CDC in, 64 */
    HAL_PCDEx_PMAConfig(&s_pcd, USB_EP_CDC_OUT, PCD_SNG_BUF, 0x2E4);         /* CDC out, 64 */

    if (ux_dcd_stm32_initialize((ULONG)USB_DRD_FS, (ULONG)&s_pcd) != UX_SUCCESS) {
        return UX_ERROR;
    }
    return UX_SUCCESS;
}

void usb_app_start(void)
{
    HAL_PCD_Start(&s_pcd);
}

/* ---------- threads ---------- */

/*
 * Audio feeder: one packet per millisecond. The I/Q FIFO is filled by the SPI
 * completion handler at the ESP32's frame rate; this thread drains it at the
 * USB frame rate. A short FIFO gives silence, a full USB buffer drops the packet.
 */
static void audio_feeder(ULONG arg)
{
    (void)arg;
    int16_t lr[APP_AUDIO_FRAMES_PER_MS * 2];
    for (;;) {
        tx_thread_sleep(1);
        sf_read(&g_iq_fifo, lr, APP_AUDIO_FRAMES_PER_MS);
        if (s_audio) {
            UX_DEVICE_CLASS_AUDIO_STREAM *stream = &s_audio->ux_device_class_audio_streams[0];
            ux_device_class_audio_frame_write(stream, (UCHAR *)lr, USB_AUDIO_PACKET_BYTES);
        }
    }
}

/* Host -> ESP32: bytes from the CDC data OUT endpoint into the control ring. */
static void cdc_rx_thread(ULONG arg)
{
    (void)arg;
    uint8_t buf[USB_CDC_PACKET_BYTES];
    for (;;) {
        ULONG actual = 0;
        if (!s_cdc || ux_device_class_cdc_acm_read(s_cdc, buf, sizeof buf, &actual) != UX_SUCCESS) {
            tx_thread_sleep(5);
            continue;
        }
        if (actual) {
            UINT old = tx_interrupt_control(TX_INT_DISABLE); /* the ring is also used from the SPI handler */
            ring_put(&g_ctl_to_esp, buf, actual);
            tx_interrupt_control(old);
        }
    }
}

/* ESP32 -> host: control bytes from the ring out on the CDC data IN endpoint. */
static void cdc_tx_thread(ULONG arg)
{
    (void)arg;
    uint8_t buf[USB_CDC_PACKET_BYTES];
    for (;;) {
        uint32_t n = 0;
        UINT old = tx_interrupt_control(TX_INT_DISABLE);
        while (n < sizeof buf) {
            int c = ring_get(&g_ctl_to_host);
            if (c < 0) {
                break;
            }
            buf[n++] = (uint8_t)c;
        }
        tx_interrupt_control(old);
        if (n && s_cdc) {
            ULONG actual = 0;
            ux_device_class_cdc_acm_write(s_cdc, buf, n, &actual);
        } else {
            tx_thread_sleep(1);
        }
    }
}

UINT usb_app_threads_create(TX_BYTE_POOL *pool)
{
    static const struct {
        TX_THREAD *thread;
        const char *name;
        void (*entry)(ULONG);
        UINT priority;
    } threads[] = {
        {&s_audio_thread, "audio feeder", audio_feeder, 8},
        {&s_cdc_rx_thread, "cdc rx", cdc_rx_thread, 10},
        {&s_cdc_tx_thread, "cdc tx", cdc_tx_thread, 10},
    };
    for (size_t i = 0; i < sizeof threads / sizeof threads[0]; i++) {
        VOID *stack;
        if (tx_byte_allocate(pool, &stack, 1024, TX_NO_WAIT) != TX_SUCCESS) {
            return TX_POOL_ERROR;
        }
        if (tx_thread_create(threads[i].thread, (CHAR *)threads[i].name, threads[i].entry, 0, stack, 1024,
                             threads[i].priority, threads[i].priority, TX_NO_TIME_SLICE, TX_AUTO_START) != TX_SUCCESS) {
            return TX_THREAD_ERROR;
        }
    }
    return TX_SUCCESS;
}

/* Forwarded from the USB_DRD_FS vector. */
void usb_app_irq(void)
{
    HAL_PCD_IRQHandler(&s_pcd);
}
