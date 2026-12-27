#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum {
    APP_DAP_OWNER_NONE = 0,
    APP_DAP_OWNER_TCP,
    APP_DAP_OWNER_USB,
} app_dap_owner_type_t;

typedef struct {
    app_dap_owner_type_t type;
    uint32_t id;
} app_dap_owner_t;

/* 在 app_main 中调用一次，统一初始化 USB、Wi-Fi 和远程服务。
 * 成功后重复调用返回 ESP_OK；部分初始化失败后应重启，不能重复初始化。 */
esp_err_t app_init(void);

/* 在 app_init 成功后由主任务调用，持续处理 TinyUSB 事件。
 * CDC 转发由 app.c 创建的独立任务处理。 */
void app_run(void);

/* DAP 入口在 USB/网络任务启动前就绪；不代表 Wi-Fi 已连接。 */
bool app_dap_is_ready(void);

/* 会话独占：同一来源、同一 id 可重复申请；其他会话立即返回
 * ESP_ERR_INVALID_STATE。id 必须非零。不要跨会话复用 id。 */
esp_err_t app_dap_acquire(app_dap_owner_t owner);

/* 执行前核对会话，并在执行期间持有同一把互斥锁。 */
esp_err_t app_dap_execute_owned(app_dap_owner_t owner,
                              const uint8_t *request, size_t request_len,
                              uint8_t *response, size_t response_capacity,
                              size_t *response_len);

/* 仅在没有会话占用时执行 Info、HostStatus、Disconnect。
 * 其他命令必须先申请会话，防止绕过会话互斥。 */
esp_err_t app_dap_execute(const uint8_t *request, size_t request_len,
                        uint8_t *response, size_t response_capacity,
                        size_t *response_len);

/* 仅持有者可以释放；先尝试 DAP_Disconnect，再清除会话，即使断开命令失败。
 * 无持有者时重复释放成功。掉线/超时也必须调用此入口。 */
esp_err_t app_dap_release(app_dap_owner_t owner);

/* RFC2217 通过统一入口访问 UART；USB CDC 的 DTR 为高时 USB 优先。
 * UART 使用独立互斥锁，不影响 DAP/SWD 会话。 */
void app_uart_network_connected(bool connected);
esp_err_t app_uart_network_write(const uint8_t *data, size_t length);
esp_err_t app_uart_network_set_baudrate(uint32_t baudrate);
esp_err_t app_uart_network_purge(unsigned purge);

#endif
