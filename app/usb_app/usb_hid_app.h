#ifndef USB_HID_APP_H
#define USB_HID_APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_err.h"

#include "DAP.h"
#include "app.h"

#include "esp_err.h"

esp_err_t usb_hid_app_init();

bool usb_hid_app_is_ready();

#endif