#ifndef WIFI_APP_H
#define WIFI_APP_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_netif.h"
#include "esp_wifi_types.h"

#include "wifi_storage.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 仅初始化存储和驱动；注册管理事件、配置 AP 后才启动无线电。 */
esp_err_t wifi_app_init(void);

/* STA 连接管理 */
esp_err_t wifi_app_connect(const char *ssid,
                           const char *password);

esp_err_t wifi_app_connect_saved(void);

esp_err_t wifi_app_disconnect(void);

bool wifi_app_is_connected(void);

/* 网络信息 */
esp_err_t wifi_app_get_ip(esp_netif_ip_info_t *ip_info);

esp_err_t wifi_app_get_sta_mac(uint8_t mac[6]);

esp_err_t wifi_app_get_ap_mac(uint8_t mac[6]);

/* Wi-Fi 凭据管理 */
esp_err_t wifi_app_save_credentials(const char *ssid,
                                    const char *password);

esp_err_t wifi_app_clear_credentials(void);

/* 扫描附近 Wi-Fi */
esp_err_t wifi_app_scan(wifi_ap_record_t *records,
                        uint16_t *count);

/* SoftAP 管理 */
esp_err_t wifi_app_start_ap(const char *ssid,
                            const char *password);

/* 停止 AP 和 STA，保留驱动初始化，供首次启动失败后重试。 */
esp_err_t wifi_app_stop(void);

esp_err_t wifi_app_stop_ap(void);

bool wifi_app_is_ap_active(void);

#ifdef __cplusplus
}
#endif

#endif
