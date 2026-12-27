#include <string.h>

#include "tusb.h"
#include "usb_board.h"
#include "info_board.h"
#include "DAP_config.h"

enum {
    ITF_NUM_HID,
    ITF_NUM_CDC,
    ITF_NUM_CDC_DATA,
    ITF_NUM_TOTAL
};

static const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = BOARD_USB_VID,
    .idProduct = BOARD_USB_PID,
    .bcdDevice = BOARD_USB_BCD,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

static const uint8_t desc_hid_report[] = {
    TUD_HID_REPORT_DESC_GENERIC_INOUT(DAP_PACKET_SIZE)
};

#define CONFIG_TOTAL_LEN \
    (TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN + TUD_CDC_DESC_LEN)

static const uint8_t desc_configuration[] = {
    /* No remote wakeup is advertised: the application does not implement it. */
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0, 100),
    TUD_HID_INOUT_DESCRIPTOR(ITF_NUM_HID, 4, HID_ITF_PROTOCOL_NONE,
                            sizeof(desc_hid_report), 0x01, 0x81,
                            DAP_PACKET_SIZE, 1),
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 5, 0x82, 16, 0x03, 0x83, 64),
};

static const char *const string_desc_arr[] = {
    NULL,
    BOARD_USB_MANUFACTURER,
    BOARD_USB_PRODUCT,
    NULL, /* Serial number comes from info_board. */
    BOARD_USB_INTERFACE,
    BOARD_USB_UART_INTERFACE,
};

static uint16_t desc_string[32];

const uint8_t *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&desc_device;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return desc_configuration;
}

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance)
{
    (void)instance;
    return desc_hid_report;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    size_t count;

    if (index == 0U) {
        desc_string[1] = 0x0409; /* English (US). */
        count = 1U;
    } else {
        if (index >= sizeof(string_desc_arr) / sizeof(string_desc_arr[0])) {
            return NULL;
        }
        const char *str = index == 3U ? info_get_unique_id() : string_desc_arr[index];
        if (str == NULL) {
            return NULL;
        }
        count = strlen(str);
        if (count > 31U) {
            count = 31U;
        }
        for (size_t i = 0U; i < count; ++i) {
            desc_string[1U + i] = (uint8_t)str[i];
        }
    }

    desc_string[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2U * count + 2U));
    return desc_string;
}
