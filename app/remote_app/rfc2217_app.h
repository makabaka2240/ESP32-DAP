#ifndef RFC2217_APP_H
#define RFC2217_APP_H

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "rfc2217_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 启动 RFC2217 UART 应用
 *
 * app.c 先初始化 UART；本模块启动网络发送任务和 RFC2217 Server，
 * 通过 app_uart_* 访问 UART，不再直接读取硬件。
 *
 * @return ESP_OK       启动成功
 *         其他错误码   启动失败
 */
esp_err_t rfc2217_app_start(void);

/* UART 接收任务调用：复制入队，由网络任务发送；队列满返回 ESP_ERR_TIMEOUT。 */
esp_err_t rfc2217_app_send(const uint8_t *data, size_t length);

#ifdef __cplusplus
}
#endif

#endif /* RFC2217_APP_H */
