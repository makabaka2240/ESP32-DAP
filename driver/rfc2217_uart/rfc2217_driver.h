#ifndef RFC2217_DRIVER_H
#define RFC2217_DRIVER_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "esp_err.h"

/**
 * @brief RFC2217事件回调
 */
typedef struct
{
    /**
     * @brief 客户端连接
     */
    void (*on_client_connected)(void);

    /**
     * @brief 客户端断开
     */
    void (*on_client_disconnected)(void);

    /**
     * @brief 收到客户端数据
     *
     * @param data   数据
     * @param length 数据长度
     */
    void (*on_data_received)(const uint8_t *data, size_t length);

    /**
     * @brief 波特率修改请求
     *
     * @param baud_rate 请求的波特率
     *
     * @return 实际接受的波特率
     */
    unsigned (*on_baudrate)(unsigned baud_rate);

    /**
     * @brief RFC2217控制请求
     *
     * @param control 控制命令
     *
     * @return 应答控制命令
     */
    unsigned (*on_control)(unsigned control);

    /**
     * @brief RFC2217清空缓冲区请求
     *
     * @param purge 清空类型
     *
     * @return 应答
     */
    unsigned (*on_purge)(unsigned purge);

} rfc2217_driver_callbacks_t;


/**
 * @brief 初始化并启动RFC2217服务器
 *
 * @param port TCP端口
 * @param callbacks RFC2217事件回调
 *
 * @return ESP_OK       成功
 * @return ESP_FAIL     启动失败
 * @return ESP_ERR_INVALID_ARG 参数错误
 */
esp_err_t rfc2217_driver_start(
    uint16_t port,
    const rfc2217_driver_callbacks_t *callbacks
);


/**
 * @brief 向RFC2217客户端发送数据
 *
 * @param data   数据
 * @param length 数据长度
 *
 * @return ESP_OK       成功
 * @return ESP_FAIL     发送失败
 */
esp_err_t rfc2217_driver_send(
    const uint8_t *data,
    size_t length
);


/**
 * @brief 判断RFC2217服务器是否已经启动
 *
 * @return true  已启动
 * @return false 未启动
 */
bool rfc2217_driver_is_started(void);

#endif