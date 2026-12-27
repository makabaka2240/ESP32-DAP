#include "sdkconfig.h"
#include "app.h"

#include "esp_check.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_private/usb_phy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "tusb.h"

#include "dap_app.h"
#include "info_board.h"
#include "usb_cdc_app.h"
#include "usb_cdc_driver.h"
#include "usb_hid_app.h"
#include "usb_hid_driver.h"
#include "uart_board.h"

#ifdef CONFIG_DAP_ENABLE_WIFI
#include "esp_event.h"
#include "esp_netif.h"
#include "rfc2217_app.h"
#include "tcp_dap_server.h"
#include "web_server.h"
#include "wifi_manager.h"
#endif

static const char *TAG = "APP";
static usb_phy_handle_t usb_phy;
static SemaphoreHandle_t dap_mutex;
static app_dap_owner_t dap_owner = { APP_DAP_OWNER_NONE, 0U };
static bool init_started;
static bool initialized;

/* 串口与 DAP 使用不同的锁；只有 uart_rx_task 读取 UART1。 */
static SemaphoreHandle_t uart_mutex;
static bool uart_network_connected;
static bool uart_using_usb;
static uint32_t uart_usb_session;
static uint32_t uart_network_baudrate = UART_BAUD_RATE;
static bool uart_format_valid;
static usb_cdc_line_coding_t uart_applied_format;

/* 以下 UART 辅助函数均在 uart_mutex 内调用。USB 打开优先于 RFC2217。 */
static bool uart_usb_active(void)
{
    return usb_cdc_app_is_ready();
}

static esp_err_t uart_sync_format(void)
{
    const bool usb = uart_usb_active();
    const uint32_t session = usb_cdc_driver_session();
    usb_cdc_line_coding_t format = {
        .baud_rate = uart_network_baudrate,
        .data_bits = 8U,
        .parity = USB_CDC_PARITY_NONE,
        .stop_bits = USB_CDC_STOP_BITS_1,
    };
    if (usb && !usb_cdc_app_get_line_coding(&format)) {
        return ESP_ERR_INVALID_STATE;
    }
    const bool changed = !uart_format_valid || uart_using_usb != usb ||
        (usb && uart_usb_session != session) ||
        uart_applied_format.baud_rate != format.baud_rate ||
        uart_applied_format.data_bits != format.data_bits ||
        uart_applied_format.parity != format.parity ||
        uart_applied_format.stop_bits != format.stop_bits;
    if (!changed) {
        return ESP_OK;
    }

    /* 先发完旧格式数据，再改参数；切换来源时清除旧会话接收数据。 */
    esp_err_t error = uart_board_wait_tx_done(pdMS_TO_TICKS(250U));
    if (error == ESP_OK) {
        error = uart_board_set_format(format.baud_rate, format.data_bits,
                                      format.parity, format.stop_bits);
    }
    if (error == ESP_OK) {
        error = uart_board_flush_input();
    }
    if (error == ESP_OK) {
        uart_applied_format = format;
        uart_using_usb = usb;
        uart_usb_session = session;
        uart_format_valid = true;
    }
    return error;
}

static esp_err_t uart_write_locked(const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0U || length > 128U) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t error = uart_sync_format();
    if (error == ESP_OK) {
        /* 小于 TX 环形缓冲区容量，并先排空，避免 uart_write_bytes 无限等待。 */
        error = uart_board_wait_tx_done(pdMS_TO_TICKS(250U));
    }
    return error == ESP_OK ? uart_board_write(data, length) : error;
}

static size_t uart_usb_received(const uint8_t *data, size_t length)
{
    xSemaphoreTake(uart_mutex, portMAX_DELAY);
    esp_err_t error = uart_usb_active() ? uart_write_locked(data, length)
                                        : ESP_ERR_INVALID_STATE;
    xSemaphoreGive(uart_mutex);
    /* 发送忙/超时由 CDC 保留数据并重试，不丢掉已从 USB 取出的数据。 */
    return error == ESP_OK ? length : 0U;
}

static void uart_usb_line_coding(const usb_cdc_line_coding_t *coding)
{
    (void)coding;
    xSemaphoreTake(uart_mutex, portMAX_DELAY);
    const esp_err_t error = uart_sync_format();
    xSemaphoreGive(uart_mutex);
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "USB UART format failed: %s", esp_err_to_name(error));
    }
}

void app_uart_network_connected(bool connected)
{
    if (uart_mutex == NULL) {
        return;
    }
    xSemaphoreTake(uart_mutex, portMAX_DELAY);
    uart_network_connected = connected;
    if (!uart_usb_active()) {
        /* 新网络连接重新按其参数设置，避免读取上一会话遗留的数据。 */
        uart_format_valid = false;
    }
    xSemaphoreGive(uart_mutex);
}

esp_err_t app_uart_network_write(const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    if (uart_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(uart_mutex, portMAX_DELAY);
    esp_err_t error = ESP_ERR_INVALID_STATE;
    if (uart_network_connected && !uart_usb_active()) {
        error = ESP_OK;
        /* RFC2217 回调可能一次收到大于 UART 发送块的数据。 */
        while (length > 0U && error == ESP_OK) {
            const size_t chunk = length < 128U ? length : 128U;
            error = uart_write_locked(data, chunk);
            data += chunk;
            length -= chunk;
            if (length > 0U && uart_usb_active()) {
                error = ESP_ERR_INVALID_STATE;
            }
        }
    }
    xSemaphoreGive(uart_mutex);
    return error;
}

esp_err_t app_uart_network_set_baudrate(uint32_t baudrate)
{
    if (baudrate == 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    if (uart_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(uart_mutex, portMAX_DELAY);
    esp_err_t error = ESP_ERR_INVALID_STATE;
    if (uart_network_connected && !uart_usb_active()) {
        const uint32_t previous = uart_network_baudrate;
        uart_network_baudrate = baudrate;
        error = uart_sync_format();
        if (error != ESP_OK) {
            uart_network_baudrate = previous;
            uart_format_valid = false;
        }
    }
    xSemaphoreGive(uart_mutex);
    return error;
}

esp_err_t app_uart_network_purge(unsigned purge)
{
    if (purge < 1U || purge > 3U) {
        return ESP_ERR_INVALID_ARG;
    }
    if (uart_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(uart_mutex, portMAX_DELAY);
    esp_err_t error = ESP_ERR_INVALID_STATE;
    if (uart_network_connected && !uart_usb_active()) {
        error = (purge & 1U) ? uart_board_flush_input() : ESP_OK;
        if (error == ESP_OK && (purge & 2U)) {
            error = uart_board_wait_tx_done(pdMS_TO_TICKS(250U));
        }
    }
    xSemaphoreGive(uart_mutex);
    return error;
}

static void uart_usb_task(void *argument)
{
    (void)argument;
    while (true) {
        /* 串口发送/参数切换可能等待 UART，不能阻塞 TinyUSB 事件任务。 */
        usb_cdc_app_task();
        vTaskDelay(pdMS_TO_TICKS(1U) > 0 ? pdMS_TO_TICKS(1U) : 1U);
    }
}

static void uart_rx_task(void *argument)
{
    (void)argument;
    uint8_t buffer[128];
    size_t pending = 0U;
    size_t offset = 0U;
    uint32_t pending_session = 0U;

    while (true) {
        xSemaphoreTake(uart_mutex, portMAX_DELAY);
        const esp_err_t error = uart_sync_format();
        const bool usb = uart_usb_active();
        const uint32_t session = usb_cdc_driver_session();
        if (!usb || pending_session != session || error != ESP_OK) {
            pending = 0U;
            offset = 0U;
        }
        if (error == ESP_OK && pending == 0U) {
            const int received = uart_board_read(buffer, sizeof(buffer), 0);
            if (received > 0) {
                if (usb) {
                    pending = (size_t)received;
                    pending_session = session;
                }
#ifdef CONFIG_DAP_ENABLE_WIFI
                else if (uart_network_connected) {
                    /* 只入队，不在 UART 锁内执行可能阻塞的 TCP 发送。 */
                    (void)rfc2217_app_send(buffer, (size_t)received);
                }
#endif
            }
        }
        if (pending > 0U) {
            const size_t written = usb_cdc_app_send(buffer + offset, pending);
            offset += written;
            pending -= written;
            if (pending == 0U) {
                offset = 0U;
            }
        }
        xSemaphoreGive(uart_mutex);
        vTaskDelay(pdMS_TO_TICKS(1U) > 0 ? pdMS_TO_TICKS(1U) : 1U);
    }
}

static bool owner_is_valid(app_dap_owner_t owner)
{
    return (owner.type == APP_DAP_OWNER_USB || owner.type == APP_DAP_OWNER_TCP) &&
           owner.id != 0U;
}

static bool owner_matches(app_dap_owner_t owner)
{
    return dap_owner.type == owner.type && dap_owner.id == owner.id;
}

bool app_dap_is_ready(void)
{
    return dap_mutex != NULL && dap_app_is_ready();
}

static esp_err_t dap_lock(void)
{
    if (!app_dap_is_ready()) {
        return ESP_ERR_INVALID_STATE;
    }
    return xSemaphoreTake(dap_mutex, portMAX_DELAY) == pdTRUE
        ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t app_dap_acquire(app_dap_owner_t owner)
{
    if (!owner_is_valid(owner)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t error = dap_lock();
    if (error != ESP_OK) {
        return error;
    }
    if (dap_owner.type == APP_DAP_OWNER_NONE || owner_matches(owner)) {
        dap_owner = owner;
    } else {
        error = ESP_ERR_INVALID_STATE;
    }
    xSemaphoreGive(dap_mutex);
    return error;
}

static esp_err_t execute_request(app_dap_owner_t owner,
                                const uint8_t *request, size_t request_len,
                                uint8_t *response, size_t response_capacity,
                                size_t *response_len)
{
    if (response_len != NULL) {
        *response_len = 0U;
    }
    if (request == NULL || request_len == 0U || response == NULL ||
        response_len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t error = dap_lock();
    if (error != ESP_OK) {
        return error;
    }

    if (owner.type == APP_DAP_OWNER_NONE) {
        /* 枚举/探测不申请会话；禁止通过此入口执行 SWD 操作或组合命令。 */
        if (dap_owner.type != APP_DAP_OWNER_NONE ||
            (request[0] != ID_DAP_Info && request[0] != ID_DAP_HostStatus &&
             request[0] != ID_DAP_Disconnect)) {
            error = ESP_ERR_INVALID_STATE;
        }
    } else if (!owner_matches(owner)) {
        error = ESP_ERR_INVALID_STATE;
    }

    if (error == ESP_OK) {
        error = dap_app_execute(request, request_len, response,
                                response_capacity, response_len);
    }
    xSemaphoreGive(dap_mutex);
    return error;
}

esp_err_t app_dap_execute_owned(app_dap_owner_t owner,
                              const uint8_t *request, size_t request_len,
                              uint8_t *response, size_t response_capacity,
                              size_t *response_len)
{
    if (!owner_is_valid(owner)) {
        if (response_len != NULL) {
            *response_len = 0U;
        }
        return ESP_ERR_INVALID_ARG;
    }
    return execute_request(owner, request, request_len, response,
                           response_capacity, response_len);
}

esp_err_t app_dap_execute(const uint8_t *request, size_t request_len,
                        uint8_t *response, size_t response_capacity,
                        size_t *response_len)
{
    const app_dap_owner_t owner = { APP_DAP_OWNER_NONE, 0U };
    return execute_request(owner, request, request_len, response,
                           response_capacity, response_len);
}

esp_err_t app_dap_release(app_dap_owner_t owner)
{
    if (!owner_is_valid(owner)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t error = dap_lock();
    if (error != ESP_OK) {
        return error;
    }
    if (dap_owner.type != APP_DAP_OWNER_NONE) {
        if (!owner_matches(owner)) {
            error = ESP_ERR_INVALID_STATE;
        } else {
            const uint8_t request[] = { ID_DAP_Disconnect };
            uint8_t response[DAP_PACKET_SIZE];
            size_t response_len = 0U;
            error = dap_app_execute(request, sizeof(request), response,
                                    sizeof(response), &response_len);
            if (error != ESP_OK) {
                ESP_LOGE(TAG, "DAP disconnect failed: %s", esp_err_to_name(error));
            }
            /* 即使目标断开失败，也不能让已掉线的会话永久占用调试器。 */
            dap_owner = (app_dap_owner_t){ APP_DAP_OWNER_NONE, 0U };
        }
    }
    xSemaphoreGive(dap_mutex);
    return error;
}

/* TinyUSB 回调中只通知会话变化，由 HID 任务通过 app_dap_release 释放。
 * 不在 USB 回调内等待 DAP 锁或执行 SWD 命令。 */
static void usb_reset_session(void)
{
    usb_hid_driver_reset_session();
    usb_cdc_driver_init();
}

void tud_mount_cb(void)
{
    usb_reset_session();
}

void tud_umount_cb(void)
{
    usb_reset_session();
}

void tud_suspend_cb(bool remote_wakeup_en)
{
    (void)remote_wakeup_en;
    usb_reset_session();
}

esp_err_t app_init(void)
{
    if (initialized) {
        return ESP_OK;
    }
    if (init_started) {
        return ESP_ERR_INVALID_STATE;
    }
    init_started = true;

    /* 必须先准备互斥锁和 DAP 执行器，再启动任何命令来源。 */
    info_init();
    dap_mutex = xSemaphoreCreateMutex();
    if (dap_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    ESP_RETURN_ON_ERROR(dap_app_init(), TAG, "DAP init failed");

    usb_hid_driver_init();
    usb_cdc_driver_init();
    usb_cdc_app_init();
    uart_mutex = xSemaphoreCreateMutex();
    if (uart_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    ESP_RETURN_ON_ERROR(uart_board_init(), TAG, "UART init failed");
    usb_cdc_app_register_rx_callback(uart_usb_received);
    usb_cdc_app_register_line_coding_callback(uart_usb_line_coding);

    const usb_phy_config_t phy_config = {
        .controller = USB_PHY_CTRL_OTG,
        .target = USB_PHY_TARGET_INT,
        .otg_mode = USB_OTG_MODE_DEVICE,
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 3, 0)
        .otg_speed = USB_PHY_SPEED_UNDEFINED,
#endif
    };
    const tusb_rhport_init_t tusb_config = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_AUTO,
    };
    ESP_RETURN_ON_ERROR(usb_new_phy(&phy_config, &usb_phy), TAG, "USB PHY init failed");
    ESP_RETURN_ON_ERROR(tusb_init(0, &tusb_config) ? ESP_OK : ESP_FAIL,
                        TAG, "TinyUSB init failed");
    ESP_RETURN_ON_ERROR(usb_hid_app_init(), TAG, "USB HID start failed");

#ifdef CONFIG_DAP_ENABLE_WIFI
    /* 网络栈和默认事件循环必须在 Wi-Fi 创建网络接口前初始化。 */
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "netif init failed");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "event loop init failed");
    ESP_RETURN_ON_ERROR(wifi_manager_start(), TAG, "Wi-Fi start failed");
    ESP_RETURN_ON_ERROR(web_server_start(), TAG, "web server start failed");
    ESP_RETURN_ON_ERROR(tcp_dap_server_start(), TAG, "EDAP start failed");
    ESP_RETURN_ON_ERROR(rfc2217_app_start(), TAG, "RFC2217 start failed");
#endif
    if (xTaskCreate(uart_rx_task, "app_uart_rx", 3072U, NULL, 5U, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(uart_usb_task, "app_uart_usb", 3072U, NULL, 5U, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    initialized = true;
#ifdef CONFIG_DAP_ENABLE_WIFI
    ESP_LOGI(TAG, "USB CMSIS-DAP, wireless EDAP and RFC2217 initialized");
#else
    ESP_LOGI(TAG, "USB CMSIS-DAP and CDC initialized (Wi-Fi disabled)");
#endif
    return ESP_OK;
}

void app_run(void)
{
    ESP_ERROR_CHECK(initialized ? ESP_OK : ESP_ERR_INVALID_STATE);
    while (true) {
        tud_task_ext(1, false);
    }
}
