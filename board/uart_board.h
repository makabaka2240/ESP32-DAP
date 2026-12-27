#ifndef UART_BOARD_H
#define UART_BOARD_H

#include <stddef.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"

#define UART_PORT   UART_NUM_1
#define UART_TX_PIN GPIO_NUM_17
#define UART_RX_PIN GPIO_NUM_18
#define UART_BAUD_RATE 115200

#define BOARD_UART_DRIVER_BUFFER_SIZE 2048U

/**
 * @brief 初始化 UART 硬件
 *
 * 配置 UART1、GPIO17/18，并安装 ESP-IDF UART 驱动。
 *
 * @return ESP_OK 成功，其他值表示错误
 */
esp_err_t uart_board_init(void);

/* 完整设置串口格式；由 app.c 在 UART 互斥锁保护下调用。 */
esp_err_t uart_board_set_format(uint32_t baudrate, uint8_t data_bits,
                               uint8_t parity, uint8_t stop_bits);

/**
 * @brief 获取 UART 外设编号
 *
 * @return UART_NUM_1
 */
uart_port_t uart_board_get_port(void);

/**
 * @brief 向 UART 发送数据
 *
 * @param data   待发送数据
 * @param length 数据长度
 *
 * @return ESP_OK 成功，其他值表示错误
 */
esp_err_t uart_board_write(
    const uint8_t *data,
    size_t length
);

/**
 * @brief 从 UART 接收缓冲区读取数据
 *
 * @param buffer        接收缓冲区
 * @param length        最大读取长度
 * @param ticks_to_wait 最长等待时间，单位为 FreeRTOS Tick
 *
 * @return 实际读取的字节数；发生错误时返回负数
 */
int uart_board_read(
    uint8_t *buffer,
    size_t length,
    TickType_t ticks_to_wait
);

/**
 * @brief 修改 UART 波特率
 *
 * @param baudrate 目标波特率
 *
 * @return ESP_OK 成功，其他值表示错误
 */
esp_err_t uart_board_set_baudrate(
    uint32_t baudrate
);

/**
 * @brief 清空 UART 硬件驱动的接收缓冲区
 *
 * @return ESP_OK 成功，其他值表示错误
 */
esp_err_t uart_board_flush_input(void);

/**
 * @brief 等待 UART 发送完成
 *
 * @param timeout_ticks 最长等待时间，单位为 FreeRTOS Tick
 *
 * @return ESP_OK 成功，ESP_ERR_TIMEOUT 表示超时
 */
esp_err_t uart_board_wait_tx_done(
    TickType_t timeout_ticks
);

#endif
