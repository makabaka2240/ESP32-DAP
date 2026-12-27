#include "uart_board.h"

#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "UART_BOARD";

esp_err_t uart_board_set_format(uint32_t baudrate, uint8_t data_bits,
                               uint8_t parity, uint8_t stop_bits)
{
    /* parity / stop_bits 使用 USB CDC 编码：0/1/2 = 无/奇/偶、1/1.5/2。 */
    if (baudrate == 0U || data_bits < 5U || data_bits > 8U ||
        parity > 2U || stop_bits > 2U) {
        return ESP_ERR_INVALID_ARG;
    }
    const uart_parity_t parity_map[] = {
        UART_PARITY_DISABLE, UART_PARITY_ODD, UART_PARITY_EVEN,
    };
    const uart_stop_bits_t stop_map[] = {
        UART_STOP_BITS_1, UART_STOP_BITS_1_5, UART_STOP_BITS_2,
    };
    const uart_config_t config = {
        .baud_rate = baudrate,
        .data_bits = (uart_word_length_t)(UART_DATA_5_BITS + data_bits - 5U),
        .parity = parity_map[parity],
        .stop_bits = stop_map[stop_bits],
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    return uart_param_config(UART_PORT, &config);
}

esp_err_t uart_board_init()
{
    const uart_config_t uart_cfg = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err;
    err = uart_param_config(UART_PORT, &uart_cfg);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "uart_param_config failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    err = uart_set_pin(
        UART_PORT,
        UART_TX_PIN,
        UART_RX_PIN,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    );
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "uart_set_pin failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    err = uart_driver_install(
        UART_PORT,
        BOARD_UART_DRIVER_BUFFER_SIZE,
        BOARD_UART_DRIVER_BUFFER_SIZE,
        0,
        NULL,
        0
    );
    
     if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG,
             "UART%d initialized: TX=%d, RX=%d, baud=%d, 8N1",
             (int)UART_PORT,
             (int)UART_TX_PIN,
             (int)UART_RX_PIN,
             UART_BAUD_RATE);

    return ESP_OK;
}

uart_port_t uart_board_get_port()
{
    return UART_PORT;
}

esp_err_t uart_board_write(const uint8_t *data, size_t length)
{
    if(data == NULL || length == 0U)
    {
        return ESP_ERR_INVALID_ARG;
    }

    const int written = uart_write_bytes(UART_PORT, data, length);

    if(written <0 || (size_t)written != length)
    {
        ESP_LOGE(TAG,
                 "UART write failed: written=%d, expected=%u",
                 written,
                 (unsigned int)length);
        
        return ESP_FAIL;
    }
    return ESP_OK;
}

int uart_board_read(uint8_t *buffer, size_t length, TickType_t ticks_to_wait)
{
    if(buffer == NULL || length == 0U)
    {
        return -1;
    }

    return uart_read_bytes(UART_PORT, buffer, length, ticks_to_wait);
}

esp_err_t uart_board_set_baudrate(uint32_t baudrate)
{
    if(baudrate == 0U)
    {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = uart_set_baudrate(UART_PORT, baudrate);

    if(err != ESP_OK)
    {
         ESP_LOGE(TAG,
                 "uart_set_baudrate failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "UART baudrate changed to %lu",
        (unsigned long)baudrate);

    return ESP_OK;
}

esp_err_t uart_board_flush_input(void)
{
    return uart_flush_input(UART_PORT);
}

esp_err_t uart_board_wait_tx_done(TickType_t timeout_ticks)
{
    return uart_wait_tx_done(UART_PORT, timeout_ticks);
}
