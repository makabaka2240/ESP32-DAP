#include "wifi_driver.h"

#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"

static const char *TAG = "WIFI_DRIVER";

static esp_netif_t *sta_netif = NULL;
static esp_netif_t *ap_netif = NULL;

static bool driver_initialized = false;
static bool driver_started = false;

static bool sta_connected = false;
static bool ap_active = false;

static void wifi_driver_event_handler(void *argument, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)argument;
    (void)event_data;

    if(event_base == WIFI_EVENT)
    {
        if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
            sta_connected = false;

            ESP_LOGI(TAG, "STA disconnected");
        }

        else if (event_id == WIFI_EVENT_STA_CONNECTED) {
            sta_connected = true;

            ESP_LOGI(TAG, "STA connected");
        }

        else if (event_id == WIFI_EVENT_AP_START) {
            ap_active = true;

            ESP_LOGI(TAG, "AP started");
        }

        else if (event_id == WIFI_EVENT_AP_STOP) {
            ap_active = false;

            ESP_LOGI(TAG, "AP stopped");
        }
    }
}

esp_err_t wifi_driver_init()
{
    if (driver_initialized) 
    {
        return ESP_OK;
    }

    esp_err_t error;

    sta_netif = esp_netif_create_default_wifi_sta();
    if (sta_netif == NULL) 
    {
        ESP_LOGE(TAG, "Failed to create default wifi sta netif");
        return ESP_ERR_NO_MEM;
    }

    ap_netif = esp_netif_create_default_wifi_ap();
    if (ap_netif == NULL) 
    {
        ESP_LOGE(TAG, "Failed to create default wifi ap netif");
        return ESP_ERR_NO_MEM;
    }

    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    error = esp_wifi_init(&config);

    if (error != ESP_OK) 
    {
        ESP_LOGE(TAG, "Failed to initialize wifi: %s", esp_err_to_name(error));
        return error;
    }

    error = esp_wifi_set_storage(WIFI_STORAGE_RAM);

    if (error != ESP_OK) {
        ESP_LOGE(TAG,
                 "esp_wifi_set_storage failed: %s",
                 esp_err_to_name(error));

        return error;
    }

    /*
     * 注册 Wi-Fi 事件
     */
    error = esp_event_handler_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        wifi_driver_event_handler,
        NULL
    );

    if (error != ESP_OK) {
        ESP_LOGE(TAG,
                 "failed to register Wi-Fi event handler: %s",
                 esp_err_to_name(error));

        return error;
    }

    driver_initialized = true;

    ESP_LOGI(TAG, "Wi-Fi driver initialized");

    return ESP_OK;   
}

esp_err_t wifi_driver_start()
{
    if(!driver_initialized)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if(driver_started)
    {
        return ESP_OK;
    }

    /* 模式和 AP 参数由调用方在启动无线电前配置。 */
    esp_err_t error = esp_wifi_start();

    if (error != ESP_OK) {
        ESP_LOGE(TAG,
                "Failed to start wifi: %s",
                esp_err_to_name(error));
        return error;
    }

    driver_started = true;

    ESP_LOGI(TAG, "Wi-Fi driver started");

    return ESP_OK;

}

esp_err_t wifi_driver_stop(void)
{
    if (!driver_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!driver_started) {
        return ESP_OK;
    }

    esp_err_t error = esp_wifi_stop();
    if (error != ESP_OK) {
        return error;
    }

    driver_started = false;
    sta_connected = false;

    return ESP_OK;
}

esp_err_t wifi_driver_sta_set_config(const char *ssid,
                                     const char *password)
{
    if (!driver_started) {
        return ESP_ERR_INVALID_STATE;
    }

    if (ssid == NULL || password == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const size_t ssid_len = strlen(ssid);
    const size_t password_len = strlen(password);

    if (ssid_len == 0 ||
        ssid_len > sizeof(((wifi_config_t *)0)->sta.ssid)) {

        return ESP_ERR_INVALID_SIZE;
    }

    if (password_len >
        sizeof(((wifi_config_t *)0)->sta.password)) {

        return ESP_ERR_INVALID_SIZE;
    }

    wifi_config_t config = {
        .sta = {
            .scan_method = WIFI_ALL_CHANNEL_SCAN,
            .sort_method = WIFI_CONNECT_AP_BY_SIGNAL,

            .threshold = {
                .authmode = WIFI_AUTH_OPEN,
            },

            .pmf_cfg = {
                .capable = true,
                .required = false,
            },
        },
    };

    memcpy(config.sta.ssid,
           ssid,
           ssid_len);

    memcpy(config.sta.password,
           password,
           password_len);

    return esp_wifi_set_config(WIFI_IF_STA, &config);
}

esp_err_t wifi_driver_sta_connect(void)
{
    if (!driver_started) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "STA connecting...");

    return esp_wifi_connect();
}

esp_err_t wifi_driver_sta_disconnect(void)
{
    if (!driver_started) {
        return ESP_ERR_INVALID_STATE;
    }

    sta_connected = false;

    return esp_wifi_disconnect();
}

bool wifi_driver_sta_is_connected(void)
{
    return sta_connected;
}

esp_err_t wifi_driver_ap_start(const char *ssid,
                               const char *password)
{
    if (!driver_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (ssid == NULL || password == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_config_t config = {
        .ap = {
            .channel = 1,
            .max_connection = 4,

            .pmf_cfg = {
                .capable = true,
                .required = false,
            },
        },
    };

    const size_t ssid_len = strlen(ssid);
    const size_t password_len = strlen(password);

    if (ssid_len == 0 ||
        ssid_len > sizeof(config.ap.ssid)) {

        return ESP_ERR_INVALID_SIZE;
    }

    if (password_len < 8 || password_len >= sizeof(config.ap.password)) {
        return ESP_ERR_INVALID_SIZE;
    }

    memcpy(config.ap.ssid,
           ssid,
           ssid_len);

    config.ap.ssid_len = ssid_len;

    memcpy(config.ap.password,
           password,
           password_len);

    config.ap.authmode = WIFI_AUTH_WPA2_PSK;

    esp_err_t error;

    error = esp_wifi_set_mode(WIFI_MODE_APSTA);

    if (error != ESP_OK) {
        return error;
    }

    error = esp_wifi_set_config(
        WIFI_IF_AP,
        &config
    );

    if (error != ESP_OK) {
        return error;
    }

    /* 首次启动时，AP+STA 模式和热点配置均先于 esp_wifi_start()。 */
    error = wifi_driver_start();
    if (error != ESP_OK) {
        return error;
    }

    /* ap_active 只由 AP_START/AP_STOP 事件确认，不提前标为已启动。 */
    ESP_LOGI(TAG, "AP start requested: %s", ssid);

    return ESP_OK;
}

esp_err_t wifi_driver_ap_stop(void)
{
    if (!driver_started) {
        return ESP_ERR_INVALID_STATE;
    }

    /*
     * 如果 STA 还需要运行，
     * 切回 STA 模式。
     */
    return esp_wifi_set_mode(WIFI_MODE_STA);
}

bool wifi_driver_ap_is_active(void)
{
    return ap_active;
}

esp_err_t wifi_driver_scan(wifi_ap_record_t *records,
                           uint16_t *count)
{
    if (!driver_started) {
        return ESP_ERR_INVALID_STATE;
    }

    if (records == NULL || count == NULL || *count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_scan_config_t scan_config = {
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };

    esp_err_t error;

    /*
     * 开始扫描并等待完成
     */
    error = esp_wifi_scan_start(
        &scan_config,
        true
    );

    if (error != ESP_OK) {
        return error;
    }

    /*
     * 获取扫描结果
     */
    return esp_wifi_scan_get_ap_records(
        count,
        records
    );
}

esp_err_t wifi_driver_get_ip(esp_netif_ip_info_t *ip_info)
{
    if (ip_info == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (sta_netif == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    return esp_netif_get_ip_info(
        sta_netif,
        ip_info
    );
}

esp_err_t wifi_driver_get_sta_mac(uint8_t mac[6])
{
    if (mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return esp_read_mac(
        mac,
        ESP_MAC_WIFI_STA
    );
}

esp_err_t wifi_driver_get_ap_mac(uint8_t mac[6])
{
    if (mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return esp_read_mac(
        mac,
        ESP_MAC_WIFI_SOFTAP
    );
}
