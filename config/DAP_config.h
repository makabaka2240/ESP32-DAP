#ifndef DAP_CONFIG_H
#define DAP_CONFIG_H

#include "driver/gpio.h"
#include "esp_timer.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"
#include "dap_board.h"

#define SWCLK_GPIO GPIO_NUM_15
#define SWDIO_GPIO GPIO_NUM_16
#define NRST_GPIO  GPIO_NUM_6

#define DAP_SWD                 1
#define DAP_JTAG                0
#define SWO_UART                0
#define SWO_MANCHESTER          0
#define SWO_STREAM              0
#define DAP_UART                0

#define DAP_PACKET_SIZE         64U
#define DAP_PACKET_COUNT        1U
#define DAP_DEFAULT_PORT        1U
#define DAP_DEFAULT_SWJ_CLOCK   1000000U

#define CPU_CLOCK               240000000U
#define IO_PORT_WRITE_CYCLES    1U
#define TIMESTAMP_CLOCK         1000000U
#define TIMESTAMP_GET()         ((uint32_t)esp_timer_get_time())
#define DELAY_SLOW_CYCLES       3U
#define DELAY_FAST_CYCLES       0U

#define PIN_SWCLK_TCK_SET()     gpio_ll_set_level(&GPIO, SWCLK_GPIO, 1U)
#define PIN_SWCLK_TCK_CLR()     gpio_ll_set_level(&GPIO, SWCLK_GPIO, 0U)
#define PIN_SWCLK_TCK_IN()      ((uint32_t)gpio_ll_get_level(&GPIO, SWCLK_GPIO))

#define PIN_SWDIO_OUT(v)        gpio_ll_set_level(&GPIO, SWDIO_GPIO, ((v) & 1U))
#define PIN_SWDIO_IN()          ((uint32_t)gpio_ll_get_level(&GPIO, SWDIO_GPIO))
#define PIN_SWDIO_OUT_ENABLE()  gpio_ll_output_enable(&GPIO, SWDIO_GPIO)
#define PIN_SWDIO_OUT_DISABLE() gpio_ll_output_disable(&GPIO, SWDIO_GPIO)

#define PIN_SWDIO_TMS_SET()     do { PIN_SWDIO_OUT_ENABLE(); PIN_SWDIO_OUT(1U); } while (0)
#define PIN_SWDIO_TMS_CLR()     do { PIN_SWDIO_OUT_ENABLE(); PIN_SWDIO_OUT(0U); } while (0)
#define PIN_SWDIO_TMS_IN()      PIN_SWDIO_IN()

/* JTAG is disabled, but these macros are referenced by shared code. */
#define PIN_TDI_OUT(v)          do { (void)(v); } while (0)
#define PIN_TDI_IN()            0U
#define PIN_TDO_IN()            0U
#define PIN_nTRST_OUT(v)        do { (void)(v); } while (0)
#define PIN_nTRST_IN()          1U

#define PIN_nRESET_OUT(v)       do { \
                                    if ((v) != 0U) { \
                                      gpio_ll_set_level(&GPIO, NRST_GPIO, 1U); \
                                      gpio_ll_output_disable(&GPIO, NRST_GPIO); \
                                    } else { \
                                      gpio_ll_set_level(&GPIO, NRST_GPIO, 0U); \
                                      gpio_ll_output_enable(&GPIO, NRST_GPIO); \
                                    } \
                                  } while (0)
#define PIN_nRESET_IN()         ((uint32_t)gpio_ll_get_level(&GPIO, NRST_GPIO))

#define LED_CONNECTED_OUT(v)    do { (void)(v); } while (0)
#define LED_RUNNING_OUT(v)      do { (void)(v); } while (0)

#define PORT_SWD_SETUP()        dap_board_init()
#define PORT_JTAG_SETUP()       dap_board_init()
#define PORT_OFF()              dap_board_off()
#define RESET_TARGET()          dap_board_reset_target()
#define DAP_SETUP()             dap_board_init()

#endif