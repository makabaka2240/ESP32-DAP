#ifndef USB_CDC_DRIVER_H
#define USB_CDC_DRIVER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    USB_CDC_PARITY_NONE = 0,
    USB_CDC_PARITY_ODD,
    USB_CDC_PARITY_EVEN

} usb_cdc_parity_t;


typedef enum
{
    USB_CDC_STOP_BITS_1 = 0,
    USB_CDC_STOP_BITS_1_5,
    USB_CDC_STOP_BITS_2

} usb_cdc_stop_bits_t;


typedef struct
{
    uint32_t baud_rate;

    uint8_t data_bits;

    usb_cdc_parity_t parity;

    usb_cdc_stop_bits_t stop_bits;

} usb_cdc_line_coding_t;

void usb_cdc_driver_init(void);


/* ============================================================
 * USB CDC 数据
 * ============================================================ */

size_t usb_cdc_driver_available(void);

size_t usb_cdc_driver_read(uint8_t *data,
                           size_t len);

size_t usb_cdc_driver_write(const uint8_t *data,
                            size_t len);

bool usb_cdc_driver_ready(void);

void usb_cdc_driver_flush(void);


/* ============================================================
 * CDC 状态
 * ============================================================ */

bool usb_cdc_driver_get_dtr(void);

/* 每次复位 USB 状态或打开/关闭串口时变化，用于丢弃旧会话待发送数据。 */
uint32_t usb_cdc_driver_session(void);


/* ============================================================
 * Line Coding
 * ============================================================ */

bool usb_cdc_driver_get_line_coding(
    usb_cdc_line_coding_t *coding
);

bool usb_cdc_driver_line_coding_changed(void);

bool usb_cdc_driver_clear_line_coding_changed(void);


/* ============================================================
 * Driver Task
 * ============================================================ */

void usb_cdc_driver_task(void);


#ifdef __cplusplus
}
#endif

#endif
