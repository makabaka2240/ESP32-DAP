#include "rfc2217_app.h"
#include "app.h"
#include "freertos/queue.h"
#include <stdatomic.h>

#define RFC2217_APP_PORT               2217U

#define RFC2217_APP_TASK_STACK_SIZE    3072U
#define RFC2217_APP_TASK_PRIORITY        5U

#define RFC2217_APP_RX_BUFFER_SIZE      128U
#define RFC2217_APP_TX_QUEUE_DEPTH       16U

/* RFC2217 协议控制值 */
#define RFC2217_WIRE_QUERY_FLOW           0U
#define RFC2217_WIRE_NO_FLOW              1U
#define RFC2217_WIRE_XON_XOFF_FLOW        2U
#define RFC2217_WIRE_HARDWARE_FLOW        3U

#define RFC2217_WIRE_QUERY_BREAK          4U
#define RFC2217_WIRE_SET_BREAK            5U
#define RFC2217_WIRE_CLEAR_BREAK          6U

#define RFC2217_WIRE_QUERY_DTR            7U
#define RFC2217_WIRE_SET_DTR              8U
#define RFC2217_WIRE_CLEAR_DTR            9U

#define RFC2217_WIRE_QUERY_RTS           10U
#define RFC2217_WIRE_SET_RTS             11U
#define RFC2217_WIRE_CLEAR_RTS           12U

static const char *TAG = "RFC2217_APP";


/* App 是否已经成功启动 */
static bool app_started;

/* 当前是否有 RFC2217 客户端连接 */
static atomic_bool client_connected;
static atomic_uint client_session;

typedef struct {
    uint32_t session;
    size_t length;
    uint8_t data[RFC2217_APP_RX_BUFFER_SIZE];
} rfc2217_tx_packet_t;

static QueueHandle_t tx_queue;

/* RFC2217 逻辑控制线状态 */
static bool dtr_state;
static bool rts_state;

/* 网络发送独立任务，慢客户端不会阻塞 USB 和 UART 接收。 */
static TaskHandle_t network_tx_task_handle;

static void app_on_client_connected()
{
    atomic_fetch_add(&client_session, 1U);
    client_connected = true;
    app_uart_network_connected(true);
    dtr_state = false;
    rts_state = false;

    ESP_LOGI(TAG, "Client connected");
}

static void app_on_client_disconnected()
{
    client_connected = false;
    atomic_fetch_add(&client_session, 1U);
    app_uart_network_connected(false);
    
    ESP_LOGI(TAG, "RF2217 client disconnected");
}

static void app_on_data_received(const uint8_t *data, size_t length)
{
    if(!client_connected)return;
    if(data == NULL || length == 0U)return;

    const esp_err_t err = app_uart_network_write(data, length);

    if(err != ESP_OK)
    {
        ESP_LOGW(TAG, "UART write failed: %s", esp_err_to_name(err));
    }
}

static unsigned app_on_baudrate(unsigned baud_rate)
{
    if(!client_connected)return 0U;
    if(baud_rate == 0U)return 0U;

    esp_err_t err = app_uart_network_set_baudrate(baud_rate);

    if(err != ESP_OK)
    {
        ESP_LOGW(TAG, "set baudrate %u failed: %s", baud_rate, esp_err_to_name(err));
        return 0U;
    }

    ESP_LOGI(TAG, "baudrate changed to %u", baud_rate);
    return baud_rate;
}

static unsigned app_on_control(unsigned control)
{
    if (!client_connected) {
        return 0U;
    }

    switch (control) {

    /* ---------- 流控 ---------- */

    case RFC2217_WIRE_QUERY_FLOW:
    case RFC2217_WIRE_NO_FLOW:
        return RFC2217_WIRE_NO_FLOW;

    case RFC2217_WIRE_XON_XOFF_FLOW:
    case RFC2217_WIRE_HARDWARE_FLOW:
        ESP_LOGW(TAG, "flow control unsupported; using none");
        return RFC2217_WIRE_NO_FLOW;

    /* ---------- BREAK ---------- */

    case RFC2217_WIRE_QUERY_BREAK:
    case RFC2217_WIRE_SET_BREAK:
    case RFC2217_WIRE_CLEAR_BREAK:
        /*
         * 当前硬件层没有实现 UART BREAK 控制。
         * 返回 CLEAR_BREAK，表示当前未置位。
         */
        return RFC2217_WIRE_CLEAR_BREAK;

    /* ---------- DTR ---------- */

    case RFC2217_WIRE_QUERY_DTR:
        return dtr_state
            ? RFC2217_WIRE_SET_DTR
            : RFC2217_WIRE_CLEAR_DTR;

    case RFC2217_WIRE_SET_DTR:
        dtr_state = true;
        return RFC2217_WIRE_SET_DTR;

    case RFC2217_WIRE_CLEAR_DTR:
        dtr_state = false;
        return RFC2217_WIRE_CLEAR_DTR;

    /* ---------- RTS ---------- */

    case RFC2217_WIRE_QUERY_RTS:
        return rts_state
            ? RFC2217_WIRE_SET_RTS
            : RFC2217_WIRE_CLEAR_RTS;

    case RFC2217_WIRE_SET_RTS:
        rts_state = true;
        return RFC2217_WIRE_SET_RTS;

    case RFC2217_WIRE_CLEAR_RTS:
        rts_state = false;
        return RFC2217_WIRE_CLEAR_RTS;

    default:
        ESP_LOGW(TAG,
                 "unsupported control command: %u",
                 control);
        return 0U;
    }
}

static unsigned app_on_purge(unsigned purge)
{
    if(!client_connected)
    {
        return 0U;
    }

    const esp_err_t err = app_uart_network_purge(purge);

    if (err != ESP_OK) {
        ESP_LOGW(TAG,
                 "purge %u failed: %s",
                 purge,
                 esp_err_to_name(err));
        return 0U;
    }

    return purge;
}

esp_err_t rfc2217_app_send(const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0U || length > RFC2217_APP_RX_BUFFER_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }
    if (tx_queue == NULL || !client_connected) {
        return ESP_ERR_INVALID_STATE;
    }
    rfc2217_tx_packet_t packet = {
        .session = atomic_load(&client_session),
        .length = length,
    };
    memcpy(packet.data, data, length);
    if (xQueueSend(tx_queue, &packet, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Network UART TX queue full, dropped %u bytes", (unsigned)length);
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

static void network_tx_task(void *argument)
{
    (void)argument;
    rfc2217_tx_packet_t packet;
    while (true) {
        if (xQueueReceive(tx_queue, &packet, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (!client_connected || packet.session != atomic_load(&client_session)) {
            continue;
        }
        const esp_err_t err = rfc2217_driver_send(packet.data, packet.length);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "RFC2217 send failed: %s", esp_err_to_name(err));
        }
    }
}

esp_err_t rfc2217_app_start(void)
{
    if(app_started)
    {
        ESP_LOGW(TAG, "app already started");
        return ESP_OK;
    }

    esp_err_t err;

    if (tx_queue == NULL) {
        tx_queue = xQueueCreate(RFC2217_APP_TX_QUEUE_DEPTH, sizeof(rfc2217_tx_packet_t));
        if (tx_queue == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    if (xTaskCreate(network_tx_task, "rfc2217_tx", RFC2217_APP_TASK_STACK_SIZE,
                    NULL, RFC2217_APP_TASK_PRIORITY, &network_tx_task_handle) != pdPASS) {
        vQueueDelete(tx_queue);
        tx_queue = NULL;
        return ESP_ERR_NO_MEM;
    }

     /* 3. 注册 RFC2217 回调 */
    const rfc2217_driver_callbacks_t callbacks = {
        .on_client_connected = app_on_client_connected,
        .on_client_disconnected = app_on_client_disconnected,
        .on_data_received = app_on_data_received,
        .on_baudrate = app_on_baudrate,
        .on_control = app_on_control,
        .on_purge = app_on_purge,
    };

    /* 4. 启动 RFC2217 Driver */
    err = rfc2217_driver_start(
        RFC2217_APP_PORT,
        &callbacks);

    if (err != ESP_OK) {

        vTaskDelete(network_tx_task_handle);
        network_tx_task_handle = NULL;
        vQueueDelete(tx_queue);
        tx_queue = NULL;

        ESP_LOGE(TAG,
                 "RFC2217 driver start failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    app_started = true;

    ESP_LOGI(TAG,
             "RFC2217 UART app started, port=%u",
             RFC2217_APP_PORT);

    return ESP_OK;
}
