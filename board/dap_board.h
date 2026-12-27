#ifndef DAP_BOARD_H
#define DAP_BOARD_H

#include "driver/gpio.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"

#define SWCLK_GPIO GPIO_NUM_15
#define SWDIO_GPIO GPIO_NUM_16
#define NRST_GPIO GPIO_NUM_6

void dap_board_init(void);
void dap_board_off(void);
uint8_t dap_board_reset_target(void);

#endif
