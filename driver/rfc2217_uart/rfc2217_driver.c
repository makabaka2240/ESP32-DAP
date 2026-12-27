#include "rfc2217_driver.h"

#include "rfc2217_server.h"
#include "esp_log.h"

#define RFC2217_DRIVER_TASK_STACK_SIZE 4096U
#define RFC2217_DRIVER_TASK_PRIORITY   5
#define RFC2217_DRIVER_TASK_CORE_ID    0

static const char *TAG = "RFC2217_DRV";

static rfc2217_server_t server;
static bool server_started;
static rfc2217_driver_callbacks_t callbacks;

static void rfc2217_driver_on_client_connected(void *context)
{
    (void)context;
    if(callbacks.on_client_connected != NULL)
    {
        callbacks.on_client_connected();
    }
}

static void rfc2217_driver_on_client_disconnected(void *context)
{
    (void)context;

    if(callbacks.on_client_disconnected != NULL)
    {
        callbacks.on_client_disconnected();
    }
}

static void driver_on_data_received(void *context, const uint8_t *data, size_t length)
{
    (void)context;

    if(callbacks.on_data_received != NULL)
    {
        callbacks.on_data_received(data, length);
    }
}

static unsigned driver_on_baudrate(void *context, unsigned baud_rate)
{
    (void)context;

    if(callbacks.on_baudrate != NULL)
    {
        return callbacks.on_baudrate(baud_rate);
    }
    return baud_rate;
}

static rfc2217_control_t driver_on_control(void *context, rfc2217_control_t control)
{
    (void)context;
    if(callbacks.on_control != NULL)
    {
        return (rfc2217_control_t)callbacks.on_control((unsigned)control);
    }

    return (rfc2217_control_t)0;
}

static rfc2217_purge_t driver_on_purge(
    void *ctx,
    rfc2217_purge_t requested_purge)
{
    (void)ctx;

    if (callbacks.on_purge != NULL)
    {
        return (rfc2217_purge_t)
            callbacks.on_purge((unsigned)requested_purge);
    }

    /* 未注册 App 回调时，保持请求值 */
    return requested_purge;
}

esp_err_t rfc2217_driver_start(uint16_t port, const rfc2217_driver_callbacks_t *callback)
{
    int ret;

    if(port == 0U || callback == NULL)
    {
        ESP_LOGE(TAG,"Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }

    if(server_started || server != NULL)
    {
        ESP_LOGW(TAG, "Server already started or initialized");
        return ESP_ERR_INVALID_STATE;
    }

    memcpy(&callbacks, callback, sizeof(callbacks));

    const rfc2217_server_config_t config =
    {
        .ctx = NULL,

        .on_client_connected = rfc2217_driver_on_client_connected,
        .on_client_disconnected = rfc2217_driver_on_client_disconnected,
        .on_data_received = driver_on_data_received,
        .on_baudrate = driver_on_baudrate,
        .on_control = driver_on_control,
        .on_purge = driver_on_purge,

        .port = port,

        .task_core_id = RFC2217_DRIVER_TASK_CORE_ID,
        .task_priority = RFC2217_DRIVER_TASK_PRIORITY,
        .task_stack_size = RFC2217_DRIVER_TASK_STACK_SIZE,
    };

    ret = rfc2217_server_create(&config, &server);

    if(ret != 0 || server == NULL)
    {
        ESP_LOGE(TAG, "Server creation failed,ret = %d", ret);

        server = NULL;
        memset(&callbacks, 0, sizeof(callbacks));
        return ESP_FAIL;
    }

    ret = rfc2217_server_start(server);

    if(ret != 0)
    {
        ESP_LOGE(TAG, "Server start failed,ret = %d", ret);

        rfc2217_server_destroy(server);
        server = NULL;
        server_started = false;
        memset(&callbacks, 0, sizeof(callbacks));
        return ESP_FAIL;
    }

    server_started = true;

    ESP_LOGI(TAG, "RFC2217 server started, port=%u",(unsigned)port);
    return ESP_OK;
}

esp_err_t rfc2217_driver_send(const uint8_t *data, size_t length)
{
    int ret;

    if(data == NULL || length == 0U)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if(!server_started || server == NULL)
    {
        ESP_LOGW(TAG, "Send failed: server not started");
        return ESP_ERR_INVALID_STATE;
    }

    ret = rfc2217_server_send_data(server, data, length);

    if(ret != 0)
    {
        ESP_LOGE(TAG, "Send data failed,ret =%d",ret);
        return ESP_FAIL;
    }
    return ESP_OK;
}

bool rfc2217_driver_is_started(void)
{
    return server_started;
}
