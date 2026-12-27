#include "wifi_manager.h"
#include "wifi_config.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "wifi_app.h"
#include "wifi_storage.h"


/* =========================================================
 * 事件位
 * ========================================================= */

#define WIFI_MANAGER_EVENT_GOT_IP          BIT0
#define WIFI_MANAGER_EVENT_DISCONNECTED    BIT1
#define WIFI_MANAGER_EVENT_NEW_CREDENTIALS BIT2
#define WIFI_MANAGER_EVENT_PROVISIONING    BIT3
#define WIFI_MANAGER_EVENT_AP_STARTED      BIT4
#define WIFI_MANAGER_EVENT_AP_STOPPED      BIT5


/* =========================================================
 * 静态变量
 * ========================================================= */

static const char *TAG = "WIFI_MANAGER";

static EventGroupHandle_t s_event_group;
static SemaphoreHandle_t s_mutex;

static bool s_started;

static wifi_manager_status_t s_status = {
    .state = WIFI_MANAGER_STATE_INITIALIZING,
};

static wifi_credentials_t s_pending_credentials;
static bool s_pending_credentials_ready;

static wifi_credentials_t s_connecting_credentials;
static bool s_connecting_new_credentials;


/* =========================================================
 * 状态管理
 * ========================================================= */

static void manager_set_state(wifi_manager_state_t state)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_status.state = state;
    xSemaphoreGive(s_mutex);
}


static void manager_set_ap_active(bool active)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_status.softap_active = active;
    xSemaphoreGive(s_mutex);
}


static void manager_set_disconnected(int32_t reason)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    s_status.sta_connected = false;
    s_status.ip_address[0] = '\0';
    s_status.disconnect_reason = reason;

    xSemaphoreGive(s_mutex);
}


static void manager_set_connected(const esp_ip4_addr_t *ip)
{
    char ip_string[WIFI_CONFIG_IP_STRING_SIZE] = {0};

    if (ip != NULL) {
        (void)snprintf(
            ip_string,
            sizeof(ip_string),
            IPSTR,
            IP2STR(ip));
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    s_status.state = WIFI_MANAGER_STATE_CONNECTED;
    s_status.sta_connected = true;
    s_status.disconnect_reason = 0;
    s_status.retry_count = 0U;

    (void)snprintf(
        s_status.ip_address,
        sizeof(s_status.ip_address),
        "%s",
        ip_string);

    xSemaphoreGive(s_mutex);
}


static void manager_set_retry_count(uint32_t count)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_status.retry_count = count;
    xSemaphoreGive(s_mutex);
}


/* =========================================================
 * Wi-Fi 事件回调
 * ========================================================= */

static void wifi_manager_event_handler(
    void *argument,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data)
{
    (void)argument;

    if (event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_DISCONNECTED) {

        int32_t reason = 0;

        if (event_data != NULL) {
            const wifi_event_sta_disconnected_t *event =
                (const wifi_event_sta_disconnected_t *)event_data;

            reason = event->reason;
        }

        manager_set_disconnected(reason);

        xEventGroupSetBits(
            s_event_group,
            WIFI_MANAGER_EVENT_DISCONNECTED);

        ESP_LOGW(TAG, "STA disconnected, reason=%ld",
                 (long)reason);
    }
    else if (event_base == IP_EVENT &&
             event_id == IP_EVENT_STA_GOT_IP) {

        const ip_event_got_ip_t *event =
            (const ip_event_got_ip_t *)event_data;

        if (event == NULL) {
            return;
        }

        manager_set_connected(&event->ip_info.ip);

        xEventGroupSetBits(
            s_event_group,
            WIFI_MANAGER_EVENT_GOT_IP);

        ESP_LOGI(TAG, "STA got IP");
    }
    else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_AP_START) {

        manager_set_ap_active(true);
        xEventGroupClearBits(s_event_group, WIFI_MANAGER_EVENT_AP_STOPPED);
        xEventGroupSetBits(s_event_group, WIFI_MANAGER_EVENT_AP_STARTED);
        ESP_LOGI(TAG, "SoftAP started");
    }
    else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_AP_STOP) {

        manager_set_ap_active(false);
        xEventGroupClearBits(s_event_group, WIFI_MANAGER_EVENT_AP_STARTED);
        xEventGroupSetBits(s_event_group, WIFI_MANAGER_EVENT_AP_STOPPED);
        ESP_LOGI(TAG, "SoftAP stopped");
    }
}


/* =========================================================
 * 凭据处理
 * ========================================================= */

static bool manager_take_pending_credentials(
    wifi_credentials_t *credentials)
{
    bool available = false;

    if (credentials == NULL) {
        return false;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    if (s_pending_credentials_ready) {
        *credentials = s_pending_credentials;
        s_pending_credentials_ready = false;
        available = true;
    }

    xSemaphoreGive(s_mutex);

    return available;
}


/* =========================================================
 * 连接控制
 * ========================================================= */

static esp_err_t manager_connect_saved(void)
{
    manager_set_state(WIFI_MANAGER_STATE_CONNECTING);

    ESP_LOGI(TAG, "Connecting using saved credentials");

    return wifi_app_connect_saved();
}


static esp_err_t manager_connect_new(
    const wifi_credentials_t *credentials)
{
    if (credentials == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    manager_set_state(WIFI_MANAGER_STATE_CONNECTING);

    ESP_LOGI(TAG, "Connecting to SSID: %s",
             credentials->ssid);

    return wifi_app_connect(
        credentials->ssid,
        credentials->password);
}


static esp_err_t manager_start_ap(void)
{
    /* AP 常驻，重复请求时不重新配置，避免打断已连接的客户端。 */
    if (wifi_app_is_ap_active()) {
        manager_set_ap_active(true);
        return ESP_OK;
    }

    esp_err_t error = wifi_app_start_ap(
        WIFI_CONFIG_AP_SSID,
        WIFI_CONFIG_AP_PASSWORD);

    if (error == ESP_OK) {
        ESP_LOGI(TAG, "AP start requested; waiting for AP_START");
    } else {
        ESP_LOGE(TAG, "Failed to start AP: %s",
                 esp_err_to_name(error));
    }

    return error;
}


static void manager_wait_for_startup_ap(void)
{
    uint32_t attempt = 0U;
    bool stop_required = false;

    while (true) {
        esp_err_t error = ESP_OK;

        manager_set_state(WIFI_MANAGER_STATE_INITIALIZING);
        ESP_LOGI(TAG, "AP startup attempt %lu/%u",
                 (unsigned long)(attempt + 1U),
                 (unsigned)WIFI_CONFIG_AP_START_MAX_ATTEMPTS);

        if (stop_required) {
            error = wifi_app_stop();
            if (error == ESP_OK) {
                /* 等上一轮 AP_STOP 已被回调处理，避免迟到事件污染下一轮。 */
                EventBits_t events = xEventGroupWaitBits(
                    s_event_group,
                    WIFI_MANAGER_EVENT_AP_STOPPED,
                    pdFALSE,
                    pdFALSE,
                    pdMS_TO_TICKS(WIFI_CONFIG_AP_START_TIMEOUT_MS));

                if ((events & WIFI_MANAGER_EVENT_AP_STOPPED) == 0U) {
                    ESP_LOGE(TAG, "Timed out waiting for previous AP_STOP");
                    error = ESP_ERR_TIMEOUT;
                } else {
                    stop_required = false;
                }
            } else {
                ESP_LOGE(TAG, "Failed to stop Wi-Fi before retry: %s",
                         esp_err_to_name(error));
            }
        }

        if (error == ESP_OK) {
            xEventGroupClearBits(s_event_group,
                                WIFI_MANAGER_EVENT_AP_STARTED |
                                WIFI_MANAGER_EVENT_AP_STOPPED);
            error = manager_start_ap();

            if (error == ESP_OK) {
                stop_required = true;

                EventBits_t events = xEventGroupWaitBits(
                    s_event_group,
                    WIFI_MANAGER_EVENT_AP_STARTED |
                    WIFI_MANAGER_EVENT_AP_STOPPED,
                    pdFALSE,
                    pdFALSE,
                    pdMS_TO_TICKS(WIFI_CONFIG_AP_START_TIMEOUT_MS));

                if ((events & WIFI_MANAGER_EVENT_AP_STARTED) != 0U &&
                    wifi_app_is_ap_active()) {
                    manager_set_state(WIFI_MANAGER_STATE_PROVISIONING);
                    ESP_LOGI(TAG, "Persistent AP confirmed: %s",
                             WIFI_CONFIG_AP_SSID);
                    return;
                }

                error = (events & WIFI_MANAGER_EVENT_AP_STOPPED) != 0U
                    ? ESP_ERR_INVALID_STATE : ESP_ERR_TIMEOUT;
                ESP_LOGW(TAG, "AP_START missing or AP stopped during startup");
            }
        }

        manager_set_state(WIFI_MANAGER_STATE_ERROR);
        ESP_LOGE(TAG, "AP startup not confirmed: %s", esp_err_to_name(error));

        attempt++;
        if (attempt >= WIFI_CONFIG_AP_START_MAX_ATTEMPTS) {
            ESP_LOGW(TAG, "AP startup failed %u times; retrying in %u ms",
                     (unsigned)WIFI_CONFIG_AP_START_MAX_ATTEMPTS,
                     (unsigned)WIFI_CONFIG_AP_START_COOLDOWN_MS);
            vTaskDelay(pdMS_TO_TICKS(WIFI_CONFIG_AP_START_COOLDOWN_MS));
            attempt = 0U;
        } else {
            vTaskDelay(pdMS_TO_TICKS(WIFI_CONFIG_AP_START_RETRY_DELAY_MS));
        }
    }
}


/* =========================================================
 * 管理任务
 * ========================================================= */

static void wifi_manager_task(void *argument)
{
    (void)argument;

    uint32_t retry_count = 0U;
    TickType_t retry_deadline = 0;
    bool retry_pending = false;

    /* 首次启动和超时重试均由已创建的任务负责，不阻塞 app.c 其他服务。 */
    manager_wait_for_startup_ap();

    /* 收到 AP_START 后才允许 STA 扫描、连接。优先处理启动期间提交的新账号。 */
    esp_err_t error = ESP_OK;
    if ((xEventGroupGetBits(s_event_group) &
         WIFI_MANAGER_EVENT_NEW_CREDENTIALS) == 0U) {
        error = manager_connect_saved();
    }

    if (error != ESP_OK) {
        ESP_LOGW(TAG, "No usable saved credentials: %s",
                 esp_err_to_name(error));

        manager_set_state(WIFI_MANAGER_STATE_PROVISIONING);

        /* 无账号时等待配网；其他临时错误走正常的重连调度。 */
        if (error != ESP_ERR_NOT_FOUND) {
            xEventGroupSetBits(s_event_group,
                               WIFI_MANAGER_EVENT_DISCONNECTED);
        }
    }

    while (true) {
        EventBits_t events = xEventGroupWaitBits(
            s_event_group,
            WIFI_MANAGER_EVENT_GOT_IP |
            WIFI_MANAGER_EVENT_DISCONNECTED |
            WIFI_MANAGER_EVENT_NEW_CREDENTIALS |
            WIFI_MANAGER_EVENT_PROVISIONING,
            pdTRUE,
            pdFALSE,
            pdMS_TO_TICKS(200));

        TickType_t now = xTaskGetTickCount();


        /* -------------------------------------------------
         * 1. STA 获取 IP
         * ------------------------------------------------- */

        if ((events & WIFI_MANAGER_EVENT_GOT_IP) != 0U) {
            retry_count = 0U;
            retry_pending = false;
            retry_deadline = 0;

            manager_set_retry_count(0U);

            /*
             * 新账号只有在拿到 IP 后才写入 NVS。
             */
            if (s_connecting_new_credentials) {
                error = wifi_app_save_credentials(
                    s_connecting_credentials.ssid,
                    s_connecting_credentials.password);

                if (error == ESP_OK) {
                    s_connecting_new_credentials = false;
                    ESP_LOGI(TAG, "New credentials saved");
                } else {
                    ESP_LOGE(TAG, "Failed to save credentials: %s",
                             esp_err_to_name(error));
                }
            }
        }


        /* -------------------------------------------------
         * 2. 用户提交新账号
         * ------------------------------------------------- */

        if ((events & WIFI_MANAGER_EVENT_NEW_CREDENTIALS) != 0U) {
            wifi_credentials_t credentials = {0};

            if (manager_take_pending_credentials(&credentials)) {
                /*
                 * 先停止当前连接，再应用新账号。
                 * 等待一小段时间让断开过程完成。
                 *
                 * 这是为了避免仍处于旧连接时切换配置。
                 */
                /* 也取消尚未成功的 STA 连接，AP 始终保留。 */
                (void)wifi_app_disconnect();
                vTaskDelay(pdMS_TO_TICKS(WIFI_CONFIG_DISCONNECT_WAIT_MS));
                manager_set_disconnected(0);

                /*
                 * 清除旧连接事件，避免旧 GOT_IP 影响新账号判断。
                 */
                xEventGroupClearBits(
                    s_event_group,
                    WIFI_MANAGER_EVENT_GOT_IP |
                    WIFI_MANAGER_EVENT_DISCONNECTED);
                events &= ~(WIFI_MANAGER_EVENT_GOT_IP |
                            WIFI_MANAGER_EVENT_DISCONNECTED);

                s_connecting_credentials = credentials;
                s_connecting_new_credentials = true;

                retry_count = 0U;
                manager_set_retry_count(0U);
                retry_pending = false;
                retry_deadline = 0;

                error = manager_connect_new(&credentials);

                if (error != ESP_OK) {
                    ESP_LOGW(TAG, "Could not start new connection: %s",
                             esp_err_to_name(error));

                    manager_set_state(
                        WIFI_MANAGER_STATE_DISCONNECTED);
                    xEventGroupSetBits(s_event_group,
                                       WIFI_MANAGER_EVENT_DISCONNECTED);
                }

                memset(&credentials, 0, sizeof(credentials));
            }
        }


        /* -------------------------------------------------
         * 3. 请求进入配网模式
         * ------------------------------------------------- */

        if ((events & WIFI_MANAGER_EVENT_PROVISIONING) != 0U) {
            error = manager_start_ap();

            if (error == ESP_OK) {
                /*
                 * 如果 STA 已经连接，保留 CONNECTED 状态；
                 * 否则进入 PROVISIONING。
                 */
                if (!wifi_app_is_connected()) {
                    manager_set_state(
                        WIFI_MANAGER_STATE_PROVISIONING);
                }
            } else {
                manager_set_state(WIFI_MANAGER_STATE_ERROR);
            }
        }


        /* -------------------------------------------------
         * 4. STA 断开
         * ------------------------------------------------- */

        if ((events & WIFI_MANAGER_EVENT_DISCONNECTED) != 0U) {
            /* 已保存账号持续重连，达到上限后只限制退避时间。 */
            if (retry_count < WIFI_CONFIG_MAX_RETRY_COUNT ||
                !s_connecting_new_credentials) {
                if (retry_count < WIFI_CONFIG_MAX_RETRY_COUNT) {
                    retry_count++;
                }
                manager_set_retry_count(retry_count);

                retry_pending = true;
                retry_deadline = now +
                    pdMS_TO_TICKS(
                        WIFI_CONFIG_RETRY_DELAY_MS * retry_count);

                manager_set_state(
                    WIFI_MANAGER_STATE_DISCONNECTED);

                ESP_LOGW(TAG, "Retry backoff level: %lu/%u (AP stays active)",
                         (unsigned long)retry_count,
                         (unsigned)WIFI_CONFIG_MAX_RETRY_COUNT);
            } else {
                retry_pending = false;

                /*
                 * 新账号失败时，不保存它。
                 * 停止本轮新账号测试，进入配网模式。
                 */
                s_connecting_new_credentials = false;

                error = manager_start_ap();

                if (error == ESP_OK) {
                    manager_set_state(
                        WIFI_MANAGER_STATE_PROVISIONING);
                } else {
                    manager_set_state(WIFI_MANAGER_STATE_ERROR);
                }

                ESP_LOGW(TAG, "New credentials failed; AP remains available");
            }
        }


        /* -------------------------------------------------
         * 5. 重连计时到期
         * ------------------------------------------------- */

        if (retry_pending &&
            (int32_t)(now - retry_deadline) >= 0) {

            retry_pending = false;

            if (s_connecting_new_credentials) {
                error = manager_connect_new(
                    &s_connecting_credentials);
            } else {
                error = manager_connect_saved();
            }

            if (error != ESP_OK) {
                ESP_LOGW(TAG, "Reconnect request failed: %s",
                         esp_err_to_name(error));

                manager_set_state(WIFI_MANAGER_STATE_DISCONNECTED);
                xEventGroupSetBits(s_event_group,
                                   WIFI_MANAGER_EVENT_DISCONNECTED);
            }
        }
    }
}


/* =========================================================
 * 对外接口
 * ========================================================= */

esp_err_t wifi_manager_start(void)
{
    if (s_started) {
        return ESP_OK;
    }

    s_event_group = xEventGroupCreate();
    s_mutex = xSemaphoreCreateMutex();

    if (s_event_group == NULL || s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    /*
     * 此处仅初始化 Storage、Driver，不启动无线电，避免漏掉启动事件。
     */
    ESP_RETURN_ON_ERROR(
        wifi_app_init(),
        TAG,
        "wifi_app_init failed");

    /* app.c 已在启动 Wi-Fi 前初始化网络栈和默认事件循环。 */

    ESP_RETURN_ON_ERROR(
        esp_event_handler_register(
            WIFI_EVENT,
            WIFI_EVENT_STA_DISCONNECTED,
            wifi_manager_event_handler,
            NULL),
        TAG,
        "register STA disconnect event failed");

    ESP_RETURN_ON_ERROR(
        esp_event_handler_register(
            IP_EVENT,
            IP_EVENT_STA_GOT_IP,
            wifi_manager_event_handler,
            NULL),
        TAG,
        "register GOT_IP event failed");

    ESP_RETURN_ON_ERROR(
        esp_event_handler_register(
            WIFI_EVENT,
            WIFI_EVENT_AP_START,
            wifi_manager_event_handler,
            NULL),
        TAG,
        "register AP start event failed");

    ESP_RETURN_ON_ERROR(
        esp_event_handler_register(
            WIFI_EVENT,
            WIFI_EVENT_AP_STOP,
            wifi_manager_event_handler,
            NULL),
        TAG,
        "register AP stop event failed");

    /* 先创建管理任务，再由任务配置 AP+STA、启动并等待 AP_START。 */
    manager_set_state(WIFI_MANAGER_STATE_INITIALIZING);

    s_started = true;

    if (xTaskCreate(
            wifi_manager_task,
            "wifi_manager",
            WIFI_CONFIG_TASK_STACK_SIZE,
            NULL,
            WIFI_CONFIG_TASK_PRIORITY,
            NULL) != pdPASS) {

        s_started = false;
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Wi-Fi manager started");

    return ESP_OK;
}


esp_err_t wifi_manager_submit_credentials(
    const char *ssid,
    const char *password)
{
    if (!s_started) {
        return ESP_ERR_INVALID_STATE;
    }

    if (ssid == NULL || password == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t ssid_len =
        strnlen(ssid, WIFI_CONFIG_SSID_MAX_LEN + 1U);

    size_t password_len =
        strnlen(password, WIFI_CONFIG_PASSWORD_MAX_LEN + 1U);

    if (ssid_len == 0U ||
        ssid_len > WIFI_CONFIG_SSID_MAX_LEN ||
        password_len > WIFI_CONFIG_PASSWORD_MAX_LEN ||
        (password_len != 0U && password_len < 8U)) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    memset(&s_pending_credentials, 0,
           sizeof(s_pending_credentials));

    memcpy(s_pending_credentials.ssid, ssid, ssid_len);
    memcpy(s_pending_credentials.password, password, password_len);

    s_pending_credentials_ready = true;

    xSemaphoreGive(s_mutex);

    xEventGroupSetBits(
        s_event_group,
        WIFI_MANAGER_EVENT_NEW_CREDENTIALS);

    return ESP_OK;
}


esp_err_t wifi_manager_request_provisioning(void)
{
    if (!s_started) {
        return ESP_ERR_INVALID_STATE;
    }

    xEventGroupSetBits(
        s_event_group,
        WIFI_MANAGER_EVENT_PROVISIONING);

    return ESP_OK;
}


esp_err_t wifi_manager_get_status(
    wifi_manager_status_t *status)
{
    if (status == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *status = s_status;
    xSemaphoreGive(s_mutex);

    return ESP_OK;
}


const char *wifi_manager_state_name(
    wifi_manager_state_t state)
{
    switch (state) {
    case WIFI_MANAGER_STATE_INITIALIZING:
        return "initializing";

    case WIFI_MANAGER_STATE_DISCONNECTED:
        return "disconnected";

    case WIFI_MANAGER_STATE_CONNECTING:
        return "connecting";

    case WIFI_MANAGER_STATE_CONNECTED:
        return "connected";

    case WIFI_MANAGER_STATE_PROVISIONING:
        return "provisioning";

    case WIFI_MANAGER_STATE_ERROR:
    default:
        return "error";
    }
}

esp_err_t wifi_manager_scan(wifi_ap_record_t *records,
                            uint16_t *count)
{
    wifi_manager_status_t status;

    if (records == NULL ||
        count == NULL ||
        *count == 0U)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (wifi_manager_get_status(&status) != ESP_OK)
    {
        return ESP_FAIL;
    }

    /* 启动尚未确认或正在连接时不扫描，避免干扰 AP 启动、STA 连接。 */
    if (!status.softap_active ||
        status.state == WIFI_MANAGER_STATE_INITIALIZING ||
        status.state == WIFI_MANAGER_STATE_ERROR ||
        status.state == WIFI_MANAGER_STATE_CONNECTING)
    {
        return ESP_ERR_INVALID_STATE;
    }

    return wifi_app_scan(records, count);
}
