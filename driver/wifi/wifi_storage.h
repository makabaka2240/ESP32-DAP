#ifndef WIFI_STORAGE_H
#define WIFI_STORAGE_H


#include "esp_err.h"

#define WIFI_SSID_MAX_LEN      32U
#define WIFI_PASSWORD_MAX_LEN  63U

typedef struct {
    char ssid[WIFI_SSID_MAX_LEN + 1U];
    char password[WIFI_PASSWORD_MAX_LEN + 1U];
} wifi_credentials_t;

esp_err_t wifi_storage_init(void);
esp_err_t wifi_storage_load(wifi_credentials_t *credentials);
esp_err_t wifi_storage_save(const wifi_credentials_t *credentials);
esp_err_t wifi_storage_clear(void);


#endif