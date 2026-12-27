#ifndef WIFI_CONFIG_H
#define WIFI_CONFIG_H

/*
 * Wi-Fi Manager 集中配置
 *
 * 这里只放可调整参数；状态机和业务逻辑放在 wifi_manager.c。
 */

#include "sdkconfig.h"

/* Wi-Fi 源文件仅在 menuconfig 中启用无线功能后编译。 */
#define WIFI_CONFIG_AP_SSID                 CONFIG_DAP_AP_SSID
#define WIFI_CONFIG_AP_PASSWORD             CONFIG_DAP_AP_PASSWORD

_Static_assert(sizeof(WIFI_CONFIG_AP_SSID) - 1 >= 1 &&
               sizeof(WIFI_CONFIG_AP_SSID) - 1 <= 32,
               "ESP32-DAP: set a 1-32 byte AP name in menuconfig");
_Static_assert(sizeof(WIFI_CONFIG_AP_PASSWORD) - 1 >= 8 &&
               sizeof(WIFI_CONFIG_AP_PASSWORD) - 1 <= 63,
               "ESP32-DAP: set an 8-63 byte WPA2 password in menuconfig");

/* 首次启动先确认 AP_START；一轮失败后退避，管理任务继续存活。 */
#define WIFI_CONFIG_AP_START_TIMEOUT_MS      5000U
#define WIFI_CONFIG_AP_START_MAX_ATTEMPTS    3U
#define WIFI_CONFIG_AP_START_RETRY_DELAY_MS  1000U
#define WIFI_CONFIG_AP_START_COOLDOWN_MS     30000U

/* STA 自动重连：保存账号持续重试，退避级别最多为 5；新账号最多重试 5 次 */
#define WIFI_CONFIG_MAX_RETRY_COUNT         5U
#define WIFI_CONFIG_RETRY_DELAY_MS          3000U

/* Manager 任务 */
#define WIFI_CONFIG_TASK_STACK_SIZE         4096U
#define WIFI_CONFIG_TASK_PRIORITY           5U

/* 字符串缓冲区与凭据长度 */
#define WIFI_CONFIG_IP_STRING_SIZE          16U
#define WIFI_CONFIG_SSID_MAX_LEN             32U
#define WIFI_CONFIG_PASSWORD_MAX_LEN         64U

/* 切换新账号时，等待旧连接断开 */
#define WIFI_CONFIG_DISCONNECT_WAIT_MS       200U

#endif /* WIFI_CONFIG_H */
