#include <assert.h>
#include <string.h>
#include "edap_protocol.h"

int main(void)
{
    const edap_frame_t request = {
        .type = EDAP_MSG_DAP_REQUEST,
        .session_id = 0x12345678,
        .sequence = 0x102,
        .payload_len = 64,
        .valid_len = 3,
    };
    const uint8_t expected[] = {
        'E', 'D', 'A', 'P', 1, 0x10, 0, 20,
        0x78, 0x56, 0x34, 0x12, 2, 1, 0, 0, 64, 0, 3, 0
    };
    uint8_t header[EDAP_HEADER_SIZE];
    edap_frame_t parsed = {0};
    edap_encode_header(&request, header);
    assert(sizeof(expected) == sizeof(header));
    assert(memcmp(expected, header, sizeof(header)) == 0);
    assert(edap_decode_header(header, &parsed));
    assert(parsed.type == request.type && parsed.flags == request.flags);
    assert(parsed.session_id == request.session_id && parsed.sequence == request.sequence);
    assert(parsed.payload_len == request.payload_len && parsed.valid_len == request.valid_len);

    /* Standard CRC-32 check vector, processed in two chunks. */
    uint32_t crc = edap_crc32_update(UINT32_MAX, (const uint8_t *)"1234", 4);
    crc = edap_crc32_update(crc, (const uint8_t *)"56789", 5);
    assert((crc ^ UINT32_MAX) == 0xcbf43926U);
    puts("EDAP v1 header and CRC-32 passed");
    return 0;
}
