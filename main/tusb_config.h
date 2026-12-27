#pragma once

#include "sdkconfig.h"

/* ESP32-S3 native USB OTG, HID CMSIS-DAP + CDC ACM. */
#define CFG_TUSB_OS                 OPT_OS_FREERTOS
#define CFG_TUSB_RHPORT0_MODE       (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#define CFG_TUD_ENABLED             1
#define CFG_TUD_HID                 1
#define CFG_TUD_CDC                 1
#define CFG_TUD_MSC                 0
#define CFG_TUD_VENDOR              0
#define CFG_TUD_CDC_NOTIFY          1
#define CFG_TUD_CDC_RX_BUFSIZE      256
#define CFG_TUD_CDC_TX_BUFSIZE      256
#define CFG_TUD_CDC_RX_EPSIZE       64
#define CFG_TUD_CDC_TX_EPSIZE       64
#define CFG_TUD_ENDPOINT0_SIZE      64
#define CFG_TUD_HID_EP_BUFSIZE      64
