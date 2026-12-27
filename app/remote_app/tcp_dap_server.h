#ifndef TCP_DAP_SERVER_H
#define TCP_DAP_SERVER_H

#include "esp_err.h"
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_system.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "lwip/inet.h"
#include "lwip/sockets.h"

#include "DAP_config.h"
#include "app.h"
#include "edap_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TCP_DAP_SERVER_PORT          3240U

esp_err_t tcp_dap_server_start(void);

#ifdef __cplusplus
}
#endif

#endif