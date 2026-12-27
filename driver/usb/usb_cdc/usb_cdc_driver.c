#include "usb_cdc_driver.h"
#include "tusb.h"
#include <string.h>
#include "freertos/FreeRTOS.h"

static portMUX_TYPE cdc_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t cdc_session = 1U;

static void cdc_next_session(void)
{
    if (++cdc_session == 0U) {
        cdc_session = 1U;
    }
}

static bool cdc_dtr = false;
static bool cdc_line_coding_changed = false;
static usb_cdc_line_coding_t cdc_line_coding =
{
    .baud_rate = 115200,
    .data_bits = 8,
    .parity = USB_CDC_PARITY_NONE,
    .stop_bits = USB_CDC_STOP_BITS_1
};

void usb_cdc_driver_init()
{
    portENTER_CRITICAL(&cdc_lock);
    cdc_next_session();
    cdc_dtr = false;
    cdc_line_coding_changed = false;
    cdc_line_coding.baud_rate = 115200;
    cdc_line_coding.data_bits = 8;
    cdc_line_coding.parity = USB_CDC_PARITY_NONE;
    cdc_line_coding.stop_bits = USB_CDC_STOP_BITS_1;
    portEXIT_CRITICAL(&cdc_lock);
}

size_t usb_cdc_driver_available()
{
    return tud_cdc_available();
}

size_t usb_cdc_driver_read(uint8_t *data, size_t len)
{
    if(data == NULL || len == 0)
    {
        return 0;
    }

    return tud_cdc_read(data, (uint32_t)len);
}

size_t usb_cdc_driver_write(const uint8_t *data, size_t len)
{
    if(data == NULL || len == 0)
    {
        return 0;
    }

    return tud_cdc_write(data, (uint32_t)len);
}

bool usb_cdc_driver_ready()
{
    return tud_cdc_ready();
}

void usb_cdc_driver_flush()
{
    tud_cdc_write_flush();
}

bool usb_cdc_driver_get_dtr()
{
    portENTER_CRITICAL(&cdc_lock);
    const bool dtr = cdc_dtr;
    portEXIT_CRITICAL(&cdc_lock);
    return dtr;
}

uint32_t usb_cdc_driver_session(void)
{
    portENTER_CRITICAL(&cdc_lock);
    const uint32_t session = cdc_session;
    portEXIT_CRITICAL(&cdc_lock);
    return session;
}

bool usb_cdc_driver_get_line_coding(usb_cdc_line_coding_t *coding)
{
    if(coding == NULL)
    {
        return false;
    }

    portENTER_CRITICAL(&cdc_lock);
    *coding = cdc_line_coding;
    portEXIT_CRITICAL(&cdc_lock);

    return true;
}

bool usb_cdc_driver_line_coding_changed(void)
{
    portENTER_CRITICAL(&cdc_lock);
    const bool changed = cdc_line_coding_changed;
    portEXIT_CRITICAL(&cdc_lock);
    return changed;
}

bool usb_cdc_driver_clear_line_coding_changed(void)
{
    portENTER_CRITICAL(&cdc_lock);
    bool changed = cdc_line_coding_changed;

    cdc_line_coding_changed = false;
    portEXIT_CRITICAL(&cdc_lock);

    return changed;
}

void tud_cdc_line_state_cb(uint8_t instance,
                           bool dtr,
                           bool rts)
{
    (void)instance;
    (void)rts;

    portENTER_CRITICAL(&cdc_lock);
    if (cdc_dtr != dtr) {
        cdc_next_session();
    }
    cdc_dtr = dtr;
    portEXIT_CRITICAL(&cdc_lock);
}

void tud_cdc_line_coding_cb(uint8_t instance, const cdc_line_coding_t *line_coding)
{
    (void)instance;

    if (line_coding == NULL) {
        return;
    }

    const cdc_line_coding_t coding = *line_coding;

    if (coding.bit_rate == 0)
    {
        return;
    }

    if (coding.data_bits < 5 ||
        coding.data_bits > 8)
    {
        return;
    }

    usb_cdc_line_coding_t new_coding;

    new_coding.baud_rate = coding.bit_rate;
    new_coding.data_bits = coding.data_bits;

    switch (coding.parity)
    {
        case 0:
            new_coding.parity = USB_CDC_PARITY_NONE;
            break;

        case 1:
            new_coding.parity = USB_CDC_PARITY_ODD;
            break;

        case 2:
            new_coding.parity = USB_CDC_PARITY_EVEN;
            break;

        default:
            return;
    }

    switch (coding.stop_bits)
    {
        case 0:
            new_coding.stop_bits = USB_CDC_STOP_BITS_1;
            break;

        case 1:
            new_coding.stop_bits = USB_CDC_STOP_BITS_1_5;
            break;

        case 2:
            new_coding.stop_bits = USB_CDC_STOP_BITS_2;
            break;

        default:
            return;
    }

    portENTER_CRITICAL(&cdc_lock);
    cdc_line_coding = new_coding;
    cdc_line_coding_changed = true;
    portEXIT_CRITICAL(&cdc_lock);
}
