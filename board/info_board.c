#include "info_board.h"

#include "esp_check.h"
#include "esp_mac.h"
#include "esp_app_desc.h"
#include "target_board.h"


static const target_cfg_t target_cfg = {
    .target_vendor = "Unknown",
    .target_part_number = "Unknown",
};

board_info_t g_board_info = {
    .target_cfg = &target_cfg,
    .board_vendor = "ESP32",
    .board_name = "ESP32-S3 CMSIS-DAP",
};

static char unique_id[24] = "ESP32S3-UNINITIALIZED";

static char mac_string[13] = "000000000000";

void info_init(void)
{
    uint8_t mac[6];

    ESP_ERROR_CHECK(esp_efuse_mac_get_default(mac));

    snprintf(
        mac_string,
        sizeof(mac_string),
        "%02X%02X%02X%02X%02X%02X",
        mac[0],
        mac[1],
        mac[2],
        mac[3],
        mac[4],
        mac[5]
    );

    snprintf(
        unique_id,
        sizeof(unique_id),
        "ESP32S3-%s",
        mac_string
    );
}

void info_set_uuid_target(uint32_t *uuid_data) { (void)uuid_data; }
void info_crc_compute(void) {}

const char *info_get_unique_id(void) { return unique_id; }
const char *info_get_board_id(void) { return "0000"; }
const char *info_get_host_id(void) { return unique_id; }
const char *info_get_target_id(void) { return "00000000"; }
const char *info_get_hic_id(void) { return "00000000"; }
const char *info_get_version(void) { return esp_app_get_description()->version; }
const char *info_get_mac(void) { return mac_string; }
const char *info_get_unique_id_string_descriptor(void) { return unique_id; }

bool info_get_bootloader_present(void) { return false; }
bool info_get_interface_present(void) { return false; }
bool info_get_config_admin_present(void) { return false; }
bool info_get_config_user_present(void) { return false; }
uint32_t info_get_crc_bootloader(void) { return 0; }
uint32_t info_get_crc_interface(void) { return 0; }
uint32_t info_get_crc_config_user(void) { return 0; }
uint32_t info_get_bootloader_version(void) { return 0; }
uint32_t info_get_interface_version(void) { return 0; }
