#ifndef EDAP_PROTOCOL_H
#define EDAP_PROTOCOL_H

#include <stdio.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "DAP_config.h"

#define EDAP_VERSION           1U
#define EDAP_HEADER_SIZE       20U
#define EDAP_CRC_SIZE          4U
#define EDAP_MAX_PAYLOAD       DAP_PACKET_SIZE
#define EDAP_MAX_FRAME_SIZE \
    (EDAP_HEADER_SIZE + EDAP_MAX_PAYLOAD + EDAP_CRC_SIZE)

#define EDAP_FLAG_RESPONSE     0x01U

typedef struct
{
    uint8_t  type;
    uint8_t  flags;

    uint32_t session_id;
    uint32_t sequence;

    uint16_t payload_len;
    uint16_t valid_len;

    uint8_t  payload[EDAP_MAX_PAYLOAD];

    uint32_t received_crc;

} edap_frame_t;

/* =========================
 * EDAP 消息类型
 * ========================= */

typedef enum
{
    EDAP_MSG_HELLO       = 0x01,
    EDAP_MSG_HELLO_ACK   = 0x02,

    EDAP_MSG_ACQUIRE     = 0x03,
    EDAP_MSG_RELEASE     = 0x04,

    EDAP_MSG_DAP_REQUEST = 0x10,
    EDAP_MSG_DAP_RESPONSE = 0x11,

    EDAP_MSG_PING        = 0x20,
    EDAP_MSG_PONG        = 0x21,

    EDAP_MSG_ERROR       = 0x7F,

} edap_message_type_t;


/* =========================
 * EDAP 错误类型
 * ========================= */

typedef enum
{
    EDAP_ERROR_BAD_FRAME    = 1,
    EDAP_ERROR_BAD_CRC      = 2,
    EDAP_ERROR_BAD_STATE    = 3,
    EDAP_ERROR_BAD_SESSION  = 4,
    EDAP_ERROR_BAD_SEQUENCE = 5,
    EDAP_ERROR_BUSY         = 6,
    EDAP_ERROR_BAD_PAYLOAD  = 7,
    EDAP_ERROR_INTERNAL     = 8,

} edap_error_t;

/* 小端数据读写 */
uint16_t edap_read_u16(const uint8_t *data);
uint32_t edap_read_u32(const uint8_t *data);

void edap_write_u16(uint8_t *data, uint16_t value);
void edap_write_u32(uint8_t *data, uint32_t value);

/* CRC32 */
uint32_t edap_crc32_update(uint32_t crc,
                           const uint8_t *data,
                           size_t length);

/* EDAP 帧头编解码 */
void edap_encode_header(const edap_frame_t *frame,
                        uint8_t header[EDAP_HEADER_SIZE]);

bool edap_decode_header(const uint8_t header[EDAP_HEADER_SIZE],
                        edap_frame_t *frame);

#endif
