#ifndef USB_CDC_APP_H
#define USB_CDC_APP_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "usb_cdc_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 单次接收缓冲区大小 */
#define USB_CDC_APP_RX_BUFFER_SIZE    64U

/* 接收数据回调 */
/* 返回已消费字节数；未消费部分保留，下一轮重试。 */
typedef size_t (*usb_cdc_app_rx_callback_t)(
    const uint8_t *data,
    size_t len
);

/* Line Coding 变化回调 */
typedef void (*usb_cdc_app_line_coding_callback_t)(
    const usb_cdc_line_coding_t *coding
);


/* ============================================================
 * 初始化与任务
 * ============================================================ */

/* 初始化 USB CDC App */
void usb_cdc_app_init(void);

/* 周期性调用，处理 USB CDC 收发 */
void usb_cdc_app_task(void);


/* ============================================================
 * 回调注册
 * ============================================================ */

/* 注册接收数据处理函数 */
void usb_cdc_app_register_rx_callback(
    usb_cdc_app_rx_callback_t callback
);

/* 注册串口参数变化处理函数 */
void usb_cdc_app_register_line_coding_callback(
    usb_cdc_app_line_coding_callback_t callback
);


/* ============================================================
 * 数据发送
 * ============================================================ */

/* 发送数据，返回实际写入 TinyUSB 的字节数 */
size_t usb_cdc_app_send(
    const uint8_t *data,
    size_t len
);


/* ============================================================
 * 状态查询
 * ============================================================ */

/* 查询 CDC 是否处于连接状态 */
bool usb_cdc_app_is_connected(void);

/* 查询当前 CDC 是否可以收发 */
bool usb_cdc_app_is_ready(void);

/* 获取当前串口参数 */
bool usb_cdc_app_get_line_coding(
    usb_cdc_line_coding_t *coding
);

#ifdef __cplusplus
}
#endif


#endif
