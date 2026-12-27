#include "wifi_storage.h"

#include <stdbool.h>
#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#define WIFI_NAMESPACE "wifi_storage"
#define WIFI_SSID_KEY   "ssid"
#define WIFI_PASS_KEY   "password"

static const char *TAG = "WIFI_STORAGE";

static bool credentials_are_valid(const wifi_credentials_t *credentials)
{
    if (credentials == NULL) {
        return false;
    }

    const size_t ssid_len = strnlen(credentials->ssid,
                                    sizeof(credentials->ssid));
    const size_t password_len = strnlen(credentials->password,
                                        sizeof(credentials->password));
    return ssid_len > 0U && ssid_len <= WIFI_SSID_MAX_LEN &&
           password_len <= WIFI_PASSWORD_MAX_LEN &&
           (password_len == 0U || password_len >= 8U);
}

esp_err_t wifi_storage_init(void)
{
    esp_err_t error = nvs_flash_init();
    if (error == ESP_ERR_NVS_NO_FREE_PAGES ||
        error == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_RETURN_ON_ERROR(nvs_flash_erase(), TAG, "failed to erase NVS");
        error = nvs_flash_init();
    }
    return error;
}

esp_err_t wifi_storage_load(wifi_credentials_t *credentials)
{
    if (credentials == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(credentials, 0, sizeof(*credentials));

    nvs_handle_t handle;
    esp_err_t error = nvs_open(WIFI_NAMESPACE, NVS_READONLY, &handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOT_FOUND;
    }
    if (error != ESP_OK) {
        return error;
    }

    size_t ssid_size = sizeof(credentials->ssid);
    size_t password_size = sizeof(credentials->password);
    error = nvs_get_str(handle, WIFI_SSID_KEY, credentials->ssid, &ssid_size);
    if (error == ESP_OK) {
        error = nvs_get_str(handle, WIFI_PASS_KEY, credentials->password,
                            &password_size);
    }
    nvs_close(handle);

    if (error == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOT_FOUND;
    }

    if (error == ESP_OK && !credentials_are_valid(credentials)) {
        memset(credentials, 0, sizeof(*credentials));
        return ESP_ERR_INVALID_SIZE;
    }
    return error;
}

esp_err_t wifi_storage_save(const wifi_credentials_t *credentials)
{
    if (!credentials_are_valid(credentials)) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t error = nvs_open(WIFI_NAMESPACE, NVS_READWRITE, &handle);
    if (error != ESP_OK) {
        return error;
    }

    error = nvs_set_str(handle, WIFI_SSID_KEY, credentials->ssid);
    if (error == ESP_OK) {
        error = nvs_set_str(handle, WIFI_PASS_KEY, credentials->password);
    }
    if (error == ESP_OK) {
        error = nvs_commit(handle);
    }
    nvs_close(handle);

    if (error == ESP_OK) {
        ESP_LOGI(TAG, "Wi-Fi credentials saved");
    }
    return error;
}

esp_err_t wifi_storage_clear(void)
{
    nvs_handle_t handle;
    esp_err_t error = nvs_open(WIFI_NAMESPACE, NVS_READWRITE, &handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (error != ESP_OK) {
        return error;
    }

    error = nvs_erase_all(handle);
    if (error == ESP_OK) {
        error = nvs_commit(handle);
    }
    nvs_close(handle);
    return error;
}
