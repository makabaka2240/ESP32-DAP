#include "usb_hid_driver.h"
#include "tusb.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef struct {
    uint8_t data[USB_HID_DRIVER_PACKET_SIZE];
    uint16_t length;
    uint32_t session;
} usb_hid_packet_t;

static StaticQueue_t queue_storage;
static uint8_t queue_buffer[USB_HID_DRIVER_QUEUE_DEPTH * sizeof(usb_hid_packet_t)];
static QueueHandle_t hid_rx_queue;
static portMUX_TYPE session_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t session_id = 1U;

void usb_hid_driver_init(void)
{
    if (hid_rx_queue == NULL) {
        hid_rx_queue = xQueueCreateStatic(USB_HID_DRIVER_QUEUE_DEPTH,
                                         sizeof(usb_hid_packet_t),
                                         queue_buffer, &queue_storage);
    }
}

bool usb_hid_driver_is_initialized(void)
{
    return hid_rx_queue != NULL;
}

uint32_t usb_hid_driver_session(void)
{
    portENTER_CRITICAL(&session_lock);
    const uint32_t session = session_id;
    portEXIT_CRITICAL(&session_lock);
    return session;
}

void usb_hid_driver_reset_session(void)
{
    portENTER_CRITICAL(&session_lock);
    if (++session_id == 0U) {
        session_id = 1U;
    }
    portEXIT_CRITICAL(&session_lock);

    if (hid_rx_queue != NULL) {
        xQueueReset(hid_rx_queue);
    }
}

bool usb_hid_driver_ready(void)
{
    return tud_hid_ready();
}

bool usb_hid_driver_send(const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0U ||
        length > USB_HID_DRIVER_PACKET_SIZE || !tud_hid_ready()) {
        return false;
    }
    return tud_hid_report(0, data, length);
}

bool usb_hid_driver_receive(uint8_t *data, size_t max_len, size_t *out_len,
                            uint32_t *session)
{
    if (out_len != NULL) {
        *out_len = 0U;
    }
    if (data == NULL || out_len == NULL || session == NULL ||
        max_len < USB_HID_DRIVER_PACKET_SIZE || hid_rx_queue == NULL) {
        return false;
    }

    usb_hid_packet_t packet;
    if (xQueueReceive(hid_rx_queue, &packet, 0) != pdTRUE) {
        return false;
    }
    memcpy(data, packet.data, packet.length);
    *out_len = packet.length;
    *session = packet.session;
    return true;
}

void usb_hid_driver_task(void)
{
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type,
                           const uint8_t *buffer, uint16_t bufsize)
{
    if (instance != 0U || report_id != 0U || report_type != HID_REPORT_TYPE_OUTPUT ||
        buffer == NULL || bufsize == 0U ||
        bufsize > USB_HID_DRIVER_PACKET_SIZE || hid_rx_queue == NULL) {
        return;
    }

    usb_hid_packet_t packet = {
        .length = bufsize,
        .session = usb_hid_driver_session(),
    };
    memcpy(packet.data, buffer, bufsize);
    (void)xQueueSend(hid_rx_queue, &packet, 0);
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                              hid_report_type_t report_type,
                              uint8_t *buffer, uint16_t reqlen)
{
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)reqlen;
    return 0U;
}
