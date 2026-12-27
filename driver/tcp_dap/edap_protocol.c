#include "edap_protocol.h"

static const uint8_t edap_magic[4]={'E','D','A','P'};

/*读取数据*/
uint16_t edap_read_u16(const uint8_t *data)
{
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

uint32_t edap_read_u32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

/*写入数据*/
void edap_write_u16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
}

void edap_write_u32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
    data[2] = (uint8_t)(value >> 16);
    data[3] = (uint8_t)(value >> 24);
}

uint32_t edap_crc32_update(uint32_t crc, const uint8_t *data, size_t length)
{
    while(length-- !=0)
    {
        crc ^= *data++;
        for(uint8_t i=0; i<8; i++)
        {
            const uint32_t mask = 0u -(crc & 1u);

            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }

    return crc;
}

void edap_encode_header(const edap_frame_t *frame, uint8_t header[EDAP_HEADER_SIZE])
{
    header[0] = edap_magic[0];
    header[1] = edap_magic[1];
    header[2] = edap_magic[2];
    header[3] = edap_magic[3];
    
    header[4] = EDAP_VERSION;
    header[5] = frame->type;
    header[6] = frame->flags;
    header[7] = EDAP_HEADER_SIZE;

    edap_write_u32(header + 8,
                   frame->session_id);

    edap_write_u32(header + 12,
                   frame->sequence);

    edap_write_u16(header + 16,
                   frame->payload_len);

    edap_write_u16(header + 18,
                   frame->valid_len);
}

bool edap_decode_header(const uint8_t header[EDAP_HEADER_SIZE], edap_frame_t *frame)
{
    if(header[0] != edap_magic[0] ||
       header[1] != edap_magic[1] ||
       header[2] != edap_magic[2] ||
       header[3] != edap_magic[3])
    {
        return false;
    }

    if(header[4] != EDAP_VERSION)
    {
        return false;
    }

    if(header[7] != EDAP_HEADER_SIZE)
    {
        return false;
    }

    frame->type = header[5];
    frame->flags = header[6];

    frame->session_id =
        edap_read_u32(header + 8);

    frame->sequence =
        edap_read_u32(header + 12);

    frame->payload_len =
        edap_read_u16(header + 16);

    frame->valid_len =
        edap_read_u16(header + 18);

    if (frame->payload_len > EDAP_MAX_PAYLOAD)
    {
        return false;
    }

    if (frame->valid_len > frame->payload_len)
    {
        return false;
    }

    return true;
}











