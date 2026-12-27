#ifndef USB_HID_DRIVER_H
#define USB_HID_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define USB_HID_DRIVER_PACKET_SIZE    64U
#define USB_HID_DRIVER_QUEUE_DEPTH    8U


/**
 * @brief 初始化 HID Driver
 */
void usb_hid_driver_init(void);

/* Driver initialization is independent of host enumeration/endpoint readiness. */
bool usb_hid_driver_is_initialized(void);

/* Invalidate queued requests on USB mount/unmount/suspend. */
void usb_hid_driver_reset_session(void);
uint32_t usb_hid_driver_session(void);


/**
 * @brief HID是否可以发送数据
 *
 * @return true  可以发送
 * @return false 当前USB端点忙
 */
bool usb_hid_driver_ready(void);


/**
 * @brief 向USB主机发送HID数据
 *
 * @param data 数据
 * @param len  数据长度
 *
 * @return true 发送成功
 * @return false 当前无法发送
 */
bool usb_hid_driver_send(const uint8_t *data, size_t len);


/**
 * @brief 从USB接收一包HID数据
 *
 * @param data     接收缓冲区
 * @param max_len  缓冲区最大长度
 * @param out_len  实际接收到的长度
 *
 * @return true  成功取出一包数据
 * @return false 当前没有数据
 */
bool usb_hid_driver_receive(uint8_t *data,
                            size_t max_len,
                            size_t *out_len,
                            uint32_t *session);


/**
 * @brief HID Driver任务
 *
 * 当前版本暂时没有实际任务逻辑，
 * 保留这个接口方便以后扩展。
 */
void usb_hid_driver_task(void);

#ifdef __cplusplus
}
#endif

#endif
