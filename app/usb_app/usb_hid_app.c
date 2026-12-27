#include "usb_hid_app.h"
#include "usb_hid_driver.h"
#include "DAP_config.h"

/* App 任务配置 */
#define USB_HID_APP_TASK_NAME          "usb_hid_app"
#define USB_HID_APP_STACK_SIZE         4096U
#define USB_HID_APP_PRIORITY           7U
#define USB_HID_APP_CORE               1

/* USB HID 轮询间隔 */
#define USB_HID_APP_POLL_INTERVAL_MS   1U

/* USB 发送失败后的最大重试次数 */
#define USB_HID_APP_SEND_RETRY_COUNT   100U

static bool usb_hid_app_ready = false;

static TickType_t usb_hid_app_poll_ticks(void)
{
    const TickType_t ticks = pdMS_TO_TICKS(USB_HID_APP_POLL_INTERVAL_MS);
    return ticks == 0U ? 1U : ticks;
}

static bool usb_hid_app_send_response(const uint8_t *response, size_t response_len,
                                      uint32_t session)
{
    if(response == NULL || response_len == 0U || response_len > DAP_PACKET_SIZE)
    {
        return false;
    }

    for (uint32_t retry = 0U; retry < USB_HID_APP_SEND_RETRY_COUNT; retry++)
    {
        if (session != usb_hid_driver_session()) {
            return false;
        }
        if(usb_hid_driver_send(response, DAP_PACKET_SIZE))
        {
            return true;
        }

        vTaskDelay(usb_hid_app_poll_ticks());
    }

    return false;
}

static void usb_hid_app_task(void *argument)
{
    (void)argument;

    uint8_t request[USB_HID_DRIVER_PACKET_SIZE];
    uint8_t response[DAP_PACKET_SIZE];

    size_t request_len = 0U;
    size_t response_len = 0U;

    esp_err_t result;
    app_dap_owner_t owner = { .type = APP_DAP_OWNER_USB, .id = usb_hid_driver_session() };
    bool acquired = false;

    while(true)
    {
        request_len = 0U;
        const uint32_t current_session = usb_hid_driver_session();
        if (owner.id != current_session) {
            if (acquired) {
                (void)app_dap_release(owner);
                acquired = false;
            }
            owner.id = current_session;
        }

        uint32_t request_session;
        if(!usb_hid_driver_receive(request, sizeof(request), &request_len, &request_session))
        {
            vTaskDelay(usb_hid_app_poll_ticks());

            continue;
        }

        if(request_len == 0U || request_len > sizeof(request) ||
           request_session != owner.id || request_session != usb_hid_driver_session())
        {
            continue;
        }

        memset(response, 0U, sizeof(response));

        response_len = 0U;

        /* Probe discovery must not reserve SWD merely because USB is plugged in. */
        const bool needs_owner = request[0] != ID_DAP_Info &&
                                 request[0] != ID_DAP_HostStatus &&
                                 request[0] != ID_DAP_Disconnect;
        bool just_acquired = false;
        result = ESP_OK;
        if (!acquired && needs_owner) {
            result = app_dap_acquire(owner);
            acquired = result == ESP_OK;
            just_acquired = acquired;
        }

        if (result == ESP_OK) {
            if (acquired) {
                result = app_dap_execute_owned(owner, request, request_len,
                                                response, sizeof(response), &response_len);
            } else {
                result = app_dap_execute(request, request_len, response,
                                         sizeof(response), &response_len);
            }
        }

        if (acquired && (request[0] == ID_DAP_Disconnect ||
                         request_session != usb_hid_driver_session() ||
                         (just_acquired && result != ESP_OK))) {
            (void)app_dap_release(owner);
            acquired = false;
        }

        /* CMSIS-DAP HID has no transport-level BUSY code. Reply, do not hang. */
        if (result != ESP_OK && response_len == 0U) {
            response[0] = ID_DAP_Invalid;
            response_len = 1U;
        }

        if(response_len == 0U || response_len > sizeof(response))
        {
            continue;
        }

        if (!usb_hid_app_send_response(response, response_len, request_session) && acquired) {
            (void)app_dap_release(owner);
            acquired = false;
        }
    }
}

esp_err_t usb_hid_app_init(void)
{
    if (usb_hid_app_ready)
    {
        return ESP_OK;
    }

    /*
     * DAP App 必须先初始化。
     */
    if (!app_dap_is_ready())
    {
        return ESP_ERR_INVALID_STATE;
    }

    /*
     * USB HID Driver 必须先初始化。
     */
    if (!usb_hid_driver_is_initialized())
    {
        return ESP_ERR_INVALID_STATE;
    }

    /*
     * 创建 USB HID App 任务。
     */
    if (xTaskCreatePinnedToCore(
            usb_hid_app_task,
            USB_HID_APP_TASK_NAME,
            USB_HID_APP_STACK_SIZE,
            NULL,
            USB_HID_APP_PRIORITY,
            NULL,
            USB_HID_APP_CORE) != pdPASS)
    {
        return ESP_ERR_NO_MEM;
    }

    usb_hid_app_ready = true;

    return ESP_OK;
}


/**
 * @brief 查询 USB HID App 初始化状态
 */
bool usb_hid_app_is_ready(void)
{
    return usb_hid_app_ready;
}
