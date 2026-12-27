#include "dap_board.h"

void dap_board_init(void)
{
    //上电初始化
    ESP_ERROR_CHECK(gpio_set_level(SWCLK_GPIO, 0));
    ESP_ERROR_CHECK(gpio_set_level(SWDIO_GPIO, 1));
    ESP_ERROR_CHECK(gpio_set_level(NRST_GPIO, 1));

    const gpio_config_t swclk_cfg = {
        .pin_bit_mask = 1ULL << SWCLK_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&swclk_cfg));

    const gpio_config_t swdio_cfg = {
        .pin_bit_mask = 1ULL << SWDIO_GPIO,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&swdio_cfg));

    const gpio_config_t reset_cfg = {
        .pin_bit_mask = 1ULL << NRST_GPIO,
        /* nRESET is open-drain, but its level is also reported through
         * CMSIS-DAP SWJ_Pins. Keep the input path enabled so that a target
         * pulling reset low is observable. */
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&reset_cfg));

    /* Release reset explicitly: high on an open-drain output means high-Z. */
    gpio_ll_output_disable(&GPIO, NRST_GPIO);
}

void dap_board_off()
{
    ESP_ERROR_CHECK(gpio_set_direction(SWCLK_GPIO, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_direction(SWDIO_GPIO, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_direction(NRST_GPIO, GPIO_MODE_INPUT));
}

uint8_t dap_board_reset_target()
{
    gpio_ll_set_level(&GPIO, NRST_GPIO, 0U);
    gpio_ll_output_enable(&GPIO, NRST_GPIO);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_ll_set_level(&GPIO, NRST_GPIO, 1U);
    gpio_ll_output_disable(&GPIO, NRST_GPIO);
    vTaskDelay(pdMS_TO_TICKS(10));
    return 1;
}