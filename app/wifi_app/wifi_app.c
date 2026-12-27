#include "wifi_app.h"

#include <string.h>

#include "wifi_driver.h"
#include "wifi_storage.h"

static bool app_initialized = false;

esp_err_t wifi_app_init()
{
    esp_err_t error;

    if(app_initialized)
    {
        return ESP_OK;
    }

    error = wifi_storage_init();
    if(error != ESP_OK)
    {
        return error;
    }

    error = wifi_driver_init();
    if(error != ESP_OK)
    {
        return error;
    }

    app_initialized = true;

    return ESP_OK;
}

esp_err_t wifi_app_connect(const char *ssid, const char *password)
{
    esp_err_t error;

    if(!app_initialized)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if(ssid == NULL || password == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    error = wifi_driver_sta_set_config(ssid, password);
    if(error != ESP_OK)
    {
        return error;
    }

    return wifi_driver_sta_connect();
}

esp_err_t wifi_app_connect_saved()
{
    wifi_credentials_t credentials = {0};

    if(!app_initialized)
    {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t error = wifi_storage_load(&credentials);
    if(error != ESP_OK)
    {
        return error;
    }

    error = wifi_app_connect(credentials.ssid, credentials.password);

    memset(credentials.ssid, 0, sizeof(credentials.ssid));

    return error;
}

esp_err_t wifi_app_disconnect(void)
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return wifi_driver_sta_disconnect();
}

bool wifi_app_is_connected(void)
{
    if (!app_initialized) {
        return false;
    }

    return wifi_driver_sta_is_connected();
}

esp_err_t wifi_app_get_ip(esp_netif_ip_info_t *ip_info)
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (ip_info == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return wifi_driver_get_ip(ip_info);
}

esp_err_t wifi_app_get_sta_mac(uint8_t mac[6])
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return wifi_driver_get_sta_mac(mac);
}

esp_err_t wifi_app_get_ap_mac(uint8_t mac[6])
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return wifi_driver_get_ap_mac(mac);
}

esp_err_t wifi_app_save_credentials(const char *ssid,
                                    const char *password)
{
    wifi_credentials_t credentials = {0};

    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (ssid == NULL || password == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /*
     * 使用有界长度检查，避免复制超出目标缓冲区。
     */
    size_t ssid_len = strnlen(ssid, sizeof(credentials.ssid));
    size_t password_len =
        strnlen(password, sizeof(credentials.password));

    if (ssid_len == 0U ||
        ssid_len > WIFI_SSID_MAX_LEN ||
        password_len > WIFI_PASSWORD_MAX_LEN ||
        (password_len != 0U && password_len < 8U)) {
        return ESP_ERR_INVALID_ARG;
    }

    memcpy(credentials.ssid, ssid, ssid_len);
    memcpy(credentials.password, password, password_len);

    esp_err_t error = wifi_storage_save(&credentials);

    memset(&credentials, 0, sizeof(credentials));

    return error;
}

esp_err_t wifi_app_clear_credentials(void)
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return wifi_storage_clear();
}

esp_err_t wifi_app_scan(wifi_ap_record_t *records,
                        uint16_t *count)
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (records == NULL || count == NULL || *count == 0U) {
        return ESP_ERR_INVALID_ARG;
    }

    return wifi_driver_scan(records, count);
}

esp_err_t wifi_app_start_ap(const char *ssid,
                            const char *password)
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (ssid == NULL || password == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return wifi_driver_ap_start(ssid, password);
}

esp_err_t wifi_app_stop(void)
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return wifi_driver_stop();
}

esp_err_t wifi_app_stop_ap(void)
{
    if (!app_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return wifi_driver_ap_stop();
}

bool wifi_app_is_ap_active(void)
{
    if (!app_initialized) {
        return false;
    }

    return wifi_driver_ap_is_active();
}
