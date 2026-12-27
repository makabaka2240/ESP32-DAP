#ifndef WIFI_DRIVER_H
#define WIFI_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_netif.h"
#include "esp_wifi.h"

#ifdef __cplusplus
extern "C" {
#endif


/* =========================
 * Wi-Fi Driver 初始化
 * ========================= */

esp_err_t wifi_driver_init(void);

/* 调用前先设置模式和配置；不会隐式切回 STA 模式。 */
esp_err_t wifi_driver_start(void);

/* 停止无线电但保留初始化及网络接口，供启动失败后的重试使用。 */
esp_err_t wifi_driver_stop(void);


/* =========================
 * STA 模式
 * ========================= */

esp_err_t wifi_driver_sta_set_config(const char *ssid,
                                     const char *password);

esp_err_t wifi_driver_sta_connect(void);

esp_err_t wifi_driver_sta_disconnect(void);

bool wifi_driver_sta_is_connected(void);


/* =========================
 * AP 模式
 * ========================= */

esp_err_t wifi_driver_ap_start(const char *ssid,
                               const char *password);

esp_err_t wifi_driver_ap_stop(void);

bool wifi_driver_ap_is_active(void);


/* =========================
 * Wi-Fi 扫描
 * ========================= */

esp_err_t wifi_driver_scan(wifi_ap_record_t *records,
                           uint16_t *count);


/* =========================
 * 网络信息
 * ========================= */

esp_err_t wifi_driver_get_ip(esp_netif_ip_info_t *ip_info);


/* =========================
 * MAC 地址
 * ========================= */

esp_err_t wifi_driver_get_sta_mac(uint8_t mac[6]);

esp_err_t wifi_driver_get_ap_mac(uint8_t mac[6]);


#ifdef __cplusplus
}
#endif

#endif
