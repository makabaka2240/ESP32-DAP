#ifndef DAP_APP_H
#define DAP_APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "DAP_config.h"
#include "DAP.h"

/* 内部 DAP 执行器。由 app.c 初始化，传输模块统一使用 app.h 的入口。 */
esp_err_t dap_app_init(void);
bool dap_app_is_ready(void);

/* 校验并同步执行一条 CMSIS-DAP 命令，不管理 USB/TCP 会话。
 * 调用方 app.c 必须持有 DAP 互斥锁。response_capacity 至少为 DAP_PACKET_SIZE。 */
esp_err_t dap_app_execute(const uint8_t *request, size_t request_len,
                          uint8_t *response, size_t response_capacity,
                          size_t *response_len);

#endif
