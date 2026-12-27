#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "wifi_config.h"
#include "esp_wifi_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    WIFI_MANAGER_STATE_INITIALIZING = 0,
    WIFI_MANAGER_STATE_DISCONNECTED,
    WIFI_MANAGER_STATE_CONNECTING,
    WIFI_MANAGER_STATE_CONNECTED,
    WIFI_MANAGER_STATE_PROVISIONING,
    WIFI_MANAGER_STATE_ERROR
} wifi_manager_state_t;

typedef struct
{
    wifi_manager_state_t state;

    /* STA 是否已经获取 IP */
    bool sta_connected;

    /* SoftAP 是否处于活动状态 */
    bool softap_active;

    /* STA IPv4 地址，例如 192.168.1.100 */
    char ip_address[WIFI_CONFIG_IP_STRING_SIZE];

    /* 最近一次 STA 断开原因 */
    int32_t disconnect_reason;

    /* 当前重连退避级别，上限为 WIFI_CONFIG_MAX_RETRY_COUNT */
    uint32_t retry_count;
} wifi_manager_status_t;

/**
 * @brief 启动 Wi-Fi 管理器
 *
 * 初始化 wifi_app、注册事件并创建管理任务后返回，不等待无线电就绪。
 * 管理任务先配置 AP+STA 和热点参数、启动并等待 AP_START，再连接 STA。
 * 首次 AP 启动失败会限次重试、退避，不退出管理任务。
 * STA 连接成功或断开均不关闭 AP；无保存账号时等待网页配网。
 */
esp_err_t wifi_manager_start(void);

/**
 * @brief 提交新的 Wi-Fi 账号
 *
 * 管理器会尝试连接。
 * 只有成功获取 IP 后，才保存新账号。
 */
esp_err_t wifi_manager_submit_credentials(
    const char *ssid,
    const char *password);

/**
 * @brief 请求启动 SoftAP 配网
 */
esp_err_t wifi_manager_request_provisioning(void);

/**
 * @brief 获取当前管理状态
 */
esp_err_t wifi_manager_get_status(
    wifi_manager_status_t *status);

/**
 * @brief 获取状态名称
 */
const char *wifi_manager_state_name(
    wifi_manager_state_t state);

esp_err_t wifi_manager_scan(wifi_ap_record_t *records,
                            uint16_t *count);

#ifdef __cplusplus
}
#endif

#endif /* WIFI_MANAGER_H */
