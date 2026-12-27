#include "usb_cdc_app.h"
#include <string.h>

#define USB_CDC_APP_RX_BUFFER_SIZE    64U
/* USB CDC 接收缓冲区 */
static uint8_t rx_buffer[USB_CDC_APP_RX_BUFFER_SIZE];
static size_t rx_pending;
static size_t rx_offset;
static uint32_t rx_session;

/* 接收数据回调 */
static usb_cdc_app_rx_callback_t rx_callback = NULL;

/* Line Coding 变化回调 */
static usb_cdc_app_line_coding_callback_t
    line_coding_callback = NULL;


void usb_cdc_app_init()
{
    memset(rx_buffer, 0, sizeof(rx_buffer));
    rx_pending = 0U;
    rx_offset = 0U;
    rx_session = 0U;

    rx_callback = NULL;
    line_coding_callback = NULL;
}

void usb_cdc_app_register_rx_callback(usb_cdc_app_rx_callback_t callback)
{
    rx_callback = callback;
}

void usb_cdc_app_register_line_coding_callback(usb_cdc_app_line_coding_callback_t callback)
{
    line_coding_callback = callback;
}

static void usb_cdc_app_receive_task()
{
    const uint32_t session = usb_cdc_driver_session();
    if (rx_session != session) {
        rx_pending = 0U;
        rx_offset = 0U;
        rx_session = session;
    }
    if (rx_pending == 0U && rx_callback != NULL) {
        size_t available = usb_cdc_driver_available();
        if (available > sizeof(rx_buffer)) {
            available = sizeof(rx_buffer);
        }
        if (available > 0U) {
            rx_pending = usb_cdc_driver_read(rx_buffer, available);
            rx_offset = 0U;
        }
    }
    if (rx_pending > 0U && rx_callback != NULL) {
        const size_t consumed = rx_callback(rx_buffer + rx_offset, rx_pending);
        if (consumed <= rx_pending) {
            rx_offset += consumed;
            rx_pending -= consumed;
        }
    }
}

static void usb_cdc_app_line_coding_task()
{
    usb_cdc_line_coding_t coding;

    if(!usb_cdc_driver_line_coding_changed())
    {
        return;
    }

    if(!usb_cdc_driver_get_line_coding(&coding))
    {
        return;
    }

    (void)usb_cdc_driver_clear_line_coding_changed();

    /*
     * 通知上层
     */
    if (line_coding_callback != NULL)
    {
        line_coding_callback(&coding);
    }
}

void usb_cdc_app_task(void)
{
    /*
     * USB 未连接时，不处理业务数据。
     *
     * 这里主动清空已经进入 CDC FIFO 的数据，
     * 避免未连接期间的旧数据在连接后被当作新数据处理。
     */
    if (!usb_cdc_app_is_connected())
    {
        rx_pending = 0U;
        rx_offset = 0U;
        uint8_t discard_buffer[USB_CDC_APP_RX_BUFFER_SIZE];

        while (usb_cdc_driver_available() > 0U)
        {
            size_t available =
                usb_cdc_driver_available();

            if (available > sizeof(discard_buffer))
            {
                available = sizeof(discard_buffer);
            }

            if (usb_cdc_driver_read(
                    discard_buffer,
                    available) == 0U)
            {
                break;
            }
        }

        return;
    }

    /*
     * 处理串口参数变化
     */
    usb_cdc_app_line_coding_task();

    /*
     * 处理接收数据
     */
    usb_cdc_app_receive_task();
}

size_t usb_cdc_app_send(
    const uint8_t *data,
    size_t len)
{
    size_t written;

    if (data == NULL || len == 0U)
    {
        return 0U;
    }

    /*
     * 未连接时不发送
     */
    if (!usb_cdc_app_is_ready())
    {
        return 0U;
    }

    /*
     * 写入 TinyUSB CDC TX FIFO
     */
    written = usb_cdc_driver_write(data, len);

    /*
     * 请求刷新发送 FIFO
     */
    if (written > 0U)
    {
        usb_cdc_driver_flush();
    }

    return written;
}

bool usb_cdc_app_is_connected(void)
{
    return usb_cdc_driver_get_dtr();
}


bool usb_cdc_app_is_ready(void)
{
    return usb_cdc_app_is_connected() &&
           usb_cdc_driver_ready();
}


bool usb_cdc_app_get_line_coding(
    usb_cdc_line_coding_t *coding)
{
    return usb_cdc_driver_get_line_coding(coding);
}
