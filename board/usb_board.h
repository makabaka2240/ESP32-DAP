#ifndef USB_BOARD_H
#define USB_BOARD_H

#include <stdint.h>

/* USB device identity */

#define BOARD_USB_VID   0xCAFE
#define BOARD_USB_PID   0x4001
#define BOARD_USB_BCD   0x0101

/* USB device strings */

#define BOARD_USB_MANUFACTURER    "ESP32"
#define BOARD_USB_PRODUCT         "ESP32-S3 CMSIS-DAP"
#define BOARD_USB_INTERFACE       "CMSIS-DAP HID"
#define BOARD_USB_UART_INTERFACE  "Target UART Bridge"


#endif