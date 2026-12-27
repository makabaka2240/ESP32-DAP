#include "tcp_dap_server.h"

#define TCP_DAP_TASK_STACK_SIZE      5120U
#define TCP_DAP_TASK_PRIORITY        5U
#define TCP_DAP_LISTEN_BACKLOG       1
/* 空闲客户端应在此时间内发送 EDAP PING，TCP keepalive 不替代应用层心跳。 */
#define TCP_DAP_SOCKET_TIMEOUT_MS    15000U
#define TCP_DAP_KEEP_IDLE_SEC        10
#define TCP_DAP_KEEP_INTERVAL_SEC    5
#define TCP_DAP_KEEP_COUNT           3

static const char *TAG = "TCP_DAP";

typedef enum
{
    TCP_DAP_RECV_OK = 0,
    TCP_DAP_RECV_CLOSED,
    TCP_DAP_RECV_BAD_HEADER,
    TCP_DAP_RECV_BAD_CRC,

} tcp_dap_recv_result_t;

typedef struct
{
    bool hello_done;
    bool acquired;

    bool response_cached;

    uint32_t session_id;

    /* 下一条期待执行的 DAP 请求序号 */
    uint32_t expected_sequence;

    /* 最近一次执行的请求及其响应 */
    uint32_t cached_sequence;
    uint32_t cached_request_crc;

    uint16_t cached_response_valid_len;

    uint8_t cached_response[DAP_PACKET_SIZE];

} tcp_dap_session_t;

static bool tcp_dap_server_started = false;

static bool tcp_dap_recv_exact(int socket_fd, uint8_t *buffer, size_t length)
{
    size_t received = 0U;
    
    while(received < length)
    {
        int count = recv(socket_fd, buffer + received, length - received, 0);

        if(count > 0)
        {
            received += (size_t)count;
        }
        else if(count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            ESP_LOGW(TAG, "TCP receive timed out");
            return false;
        }
        else if(count < 0 && errno == EINTR)
        {
            continue;
        }
        else
        {
            return false;
        }
    }

    return true;
}

static bool tcp_dap_send_all(int socket_fd, const uint8_t *buffer, size_t length)
{
    size_t sent = 0U;

    while(sent < length)
    {
        int count = send(socket_fd, buffer + sent, length - sent, 0);

        if(count > 0)
        {
            sent += (size_t)count;
        }
        else if(count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            ESP_LOGW(TAG, "TCP send timed out");
            return false;
        }
        else if(count < 0 && errno == EINTR)
        {
            continue;
        }
        else
        {
            return false;
        }
    }

    return true;
}

static tcp_dap_recv_result_t tcp_dap_receive_frame(int socket_fd, edap_frame_t *frame)
{
    uint8_t header[EDAP_HEADER_SIZE];
    uint8_t crc_bytes[EDAP_CRC_SIZE];

    if(!tcp_dap_recv_exact(socket_fd, header, sizeof(header)))
    {
        return TCP_DAP_RECV_CLOSED;
    }

    memset(frame, 0, sizeof(*frame));

    if(!edap_decode_header(header, frame))
    {
        ESP_LOGW(TAG, "Invalid EDAP header");

        return TCP_DAP_RECV_BAD_HEADER;
    }

    if(frame->payload_len > 0U)
    {
        if(!tcp_dap_recv_exact(socket_fd, frame->payload, frame->payload_len))
        {
            return TCP_DAP_RECV_CLOSED;
        }
    }

    if(!tcp_dap_recv_exact(socket_fd, crc_bytes, sizeof(crc_bytes)))
    {
        return TCP_DAP_RECV_CLOSED;
    }

    frame->received_crc = edap_read_u32(crc_bytes);


    /*
     * 5. 计算 CRC32
     *
     * 覆盖：
     *   20 字节帧头 + payload
     *
     * 不包括 CRC 字段本身。
     */
    uint32_t crc = edap_crc32_update(
        UINT32_MAX,
        header,
        sizeof(header));

    crc = edap_crc32_update(
        crc,
        frame->payload,
        frame->payload_len);

    crc ^= UINT32_MAX;

    if (crc != frame->received_crc)
    {
        ESP_LOGW(TAG, "EDAP CRC mismatch");

        return TCP_DAP_RECV_BAD_CRC;
    }

    return TCP_DAP_RECV_OK;
}

static bool tcp_dap_send_frame(int socket_fd, uint8_t type, uint8_t flags, uint32_t session_id,
                            uint32_t sequence, const uint8_t *payload, size_t payload_len, uint16_t valid_len)
{
    uint8_t encoded[EDAP_MAX_FRAME_SIZE];

    edap_frame_t frame = {0};

     if (payload_len > EDAP_MAX_PAYLOAD ||
        valid_len > payload_len)
    {
        return false;
    }

    if (payload_len > 0U && payload == NULL)
    {
        return false;
    }

    /*
     * 2. 填充帧头字段
     */
    frame.type       = type;
    frame.flags      = flags;
    frame.session_id = session_id;
    frame.sequence   = sequence;
    frame.payload_len = payload_len;
    frame.valid_len   = valid_len;

    /*
     * 3. 编码帧头
     */
    edap_encode_header(&frame, encoded);

    /*
     * 4. 复制 payload
     */
    if (payload_len > 0U)
    {
        memcpy(encoded + EDAP_HEADER_SIZE,
               payload,
               payload_len);
    }

     /*
     * 5. 计算 CRC32
     */
    uint32_t crc = edap_crc32_update(
        UINT32_MAX,
        encoded,
        EDAP_HEADER_SIZE + payload_len);

    crc ^= UINT32_MAX;

    /*
     * 6. 写入 CRC32
     */
    edap_write_u32(
        encoded + EDAP_HEADER_SIZE + payload_len,
        crc);

    /*
     * 7. 发送完整 EDAP 帧
     */
    const size_t frame_len =
        EDAP_HEADER_SIZE +
        payload_len +
        EDAP_CRC_SIZE;

    return tcp_dap_send_all(socket_fd,
                            encoded,
                            frame_len);
}

static bool tcp_dap_send_error(int socket_fd,
                               const tcp_dap_session_t *session,
                               uint32_t sequence,
                               edap_error_t error)
{
    uint8_t payload[2];

    edap_write_u16(payload, (uint16_t)error);

    return tcp_dap_send_frame(
        socket_fd,
        EDAP_MSG_ERROR,
        EDAP_FLAG_RESPONSE,
        session->session_id,
        sequence,
        payload,
        sizeof(payload),
        sizeof(payload));
}

static uint32_t tcp_dap_create_session_id(void)
{
    uint32_t session_id;

    do
    {
        session_id = esp_random();

    } while (session_id == 0U);

    return session_id;
}

static app_dap_owner_t tcp_dap_owner(const tcp_dap_session_t *session)
{
    app_dap_owner_t owner = {
        .type = APP_DAP_OWNER_TCP,
        .id = session->session_id,
    };

    return owner;
}

static bool tcp_dap_configure_client_socket(int socket_fd)
{
    const struct timeval timeout = {
        .tv_sec = TCP_DAP_SOCKET_TIMEOUT_MS / 1000U,
        .tv_usec = (TCP_DAP_SOCKET_TIMEOUT_MS % 1000U) * 1000U,
    };
    const int enabled = 1;
    const int nodelay = 1;
    const int keep_idle = TCP_DAP_KEEP_IDLE_SEC;
    const int keep_interval = TCP_DAP_KEEP_INTERVAL_SEC;
    const int keep_count = TCP_DAP_KEEP_COUNT;

    if (setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) < 0)
    {
        ESP_LOGW(TAG, "SO_RCVTIMEO failed, errno=%d", errno);
        return false;
    }
    if (setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO,
                   &timeout, sizeof(timeout)) < 0)
    {
        ESP_LOGW(TAG, "SO_SNDTIMEO failed, errno=%d", errno);
        return false;
    }
    if (setsockopt(socket_fd, SOL_SOCKET, SO_KEEPALIVE,
                   &enabled, sizeof(enabled)) < 0)
    {
        ESP_LOGW(TAG, "SO_KEEPALIVE failed, errno=%d", errno);
        return false;
    }
    if (setsockopt(socket_fd, IPPROTO_TCP, TCP_NODELAY,
                   &nodelay, sizeof(nodelay)) < 0)
    {
        ESP_LOGW(TAG, "TCP_NODELAY failed, errno=%d", errno);
        return false;
    }
    if (setsockopt(socket_fd, IPPROTO_TCP, TCP_KEEPIDLE,
                   &keep_idle, sizeof(keep_idle)) < 0)
    {
        ESP_LOGW(TAG, "TCP_KEEPIDLE failed, errno=%d", errno);
        return false;
    }
    if (setsockopt(socket_fd, IPPROTO_TCP, TCP_KEEPINTVL,
                   &keep_interval, sizeof(keep_interval)) < 0)
    {
        ESP_LOGW(TAG, "TCP_KEEPINTVL failed, errno=%d", errno);
        return false;
    }
    if (setsockopt(socket_fd, IPPROTO_TCP, TCP_KEEPCNT,
                   &keep_count, sizeof(keep_count)) < 0)
    {
        ESP_LOGW(TAG, "TCP_KEEPCNT failed, errno=%d", errno);
        return false;
    }

    return true;
}

static bool tcp_dap_handle_hello(int socket_fd, tcp_dap_session_t *session, const edap_frame_t *request)
{
    /*
     * HELLO 必须使用 session_id = 0。
     * HELLO 请求不携带 payload。
     */
    
    if (request->session_id != 0U ||
        request->payload_len != 0U ||
        request->valid_len != 0U ||
        session->hello_done)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_STATE);
    }

    session->session_id = tcp_dap_create_session_id();

    session->hello_done = true;
    session->acquired = false;

    session->expected_sequence = 1U;
    session->response_cached = false;

    const uint8_t capabilities[4] = {
        (uint8_t)DAP_PACKET_SIZE,
        (uint8_t)(DAP_PACKET_SIZE >> 8),
        1U,
        1U,
    };

    ESP_LOGI(TAG,
             "HELLO accepted, session=%" PRIu32,
             session->session_id);
    
    return tcp_dap_send_frame(
        socket_fd,
        EDAP_MSG_HELLO_ACK,
        EDAP_FLAG_RESPONSE,
        session->session_id,
        request->sequence,
        capabilities,
        sizeof(capabilities),
        sizeof(capabilities)
    );
}

static bool tcp_dap_handle_acquire(int socket_fd, tcp_dap_session_t *session, const edap_frame_t *request)
{
    if(!session->hello_done)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_STATE);
    }

    if(request->session_id != session->session_id)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_SESSION);
    }

    if(request->payload_len != 0U || request->valid_len != 0U)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_PAYLOAD);
    }

    const esp_err_t result = app_dap_acquire(tcp_dap_owner(session));
    if (result != ESP_OK)
    {
        ESP_LOGW(TAG, "DAP acquire failed: %s", esp_err_to_name(result));
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            result == ESP_ERR_INVALID_STATE ? EDAP_ERROR_BUSY : EDAP_ERROR_INTERNAL);
    }

    session->acquired = true;

    ESP_LOGI(TAG, "TCP session acquired");

    return tcp_dap_send_frame(
        socket_fd,
        EDAP_MSG_ACQUIRE,
        EDAP_FLAG_RESPONSE,
        session->session_id,
        request->sequence,
        NULL,
        0U,
        0U);
}

static bool tcp_dap_handle_release(int socket_fd, tcp_dap_session_t *session, const edap_frame_t *request)
{
    if (!session->hello_done ||
        request->session_id != session->session_id)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_SESSION);
    }

    if (!session->acquired)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_STATE);
    }

    if (request->payload_len != 0U ||
        request->valid_len != 0U)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_PAYLOAD);
    }

    const esp_err_t result = app_dap_release(tcp_dap_owner(session));
    if (result != ESP_OK)
    {
        ESP_LOGW(TAG, "DAP release failed: %s", esp_err_to_name(result));
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            result == ESP_ERR_INVALID_STATE ? EDAP_ERROR_BAD_STATE : EDAP_ERROR_INTERNAL);
    }

    session->acquired = false;
    session->response_cached = false;

    ESP_LOGI(TAG, "TCP session released");

    return tcp_dap_send_frame(
        socket_fd,
        EDAP_MSG_RELEASE,
        EDAP_FLAG_RESPONSE,
        session->session_id,
        request->sequence,
        NULL,
        0U,
        0U);
}

static bool tcp_dap_send_cached_response(int socket_fd, tcp_dap_session_t *session)
{
    return tcp_dap_send_frame(
        socket_fd,
        EDAP_MSG_DAP_RESPONSE,
        EDAP_FLAG_RESPONSE,
        session->session_id,
        session->cached_sequence,
        session->cached_response,
        DAP_PACKET_SIZE,
        session->cached_response_valid_len);
}

static bool tcp_dap_handle_request(int socket_fd, tcp_dap_session_t *session, const edap_frame_t *request)
{
    if(!session->acquired)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_STATE);
    }

     if (request->session_id != session->session_id)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_SESSION);
    }

    if (request->payload_len != DAP_PACKET_SIZE ||
        request->valid_len == 0U ||
        request->valid_len > DAP_PACKET_SIZE)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_PAYLOAD);
    }

        /*
     * 4. 检查是否为上一条请求的重传
     *
     * 同一 sequence + 相同请求 CRC：
     *     返回缓存响应，不重复执行。
     *
     * 同一 sequence + 不同请求 CRC：
     *     视为冲突请求。
     */
    if (session->response_cached &&
        request->sequence == session->cached_sequence)
    {
        if (request->received_crc !=
            session->cached_request_crc)
        {
            return tcp_dap_send_error(
                socket_fd,
                session,
                request->sequence,
                EDAP_ERROR_BAD_SEQUENCE);
        }

        return tcp_dap_send_cached_response(
            socket_fd,
            session);
    }

     /*
     * 5. 检查请求序号
     */
    if (request->sequence != session->expected_sequence)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_SEQUENCE);
    }

   
    uint8_t response[DAP_PACKET_SIZE] = {0};
    size_t response_len = 0U;

    esp_err_t result = app_dap_execute_owned(
        tcp_dap_owner(session),
        request->payload,
        request->valid_len,
        response,
        sizeof(response),
        &response_len);
    
     if (result != ESP_OK)
    {
        if (response_len == 0U ||
            response_len > DAP_PACKET_SIZE)
        {
            ESP_LOGE(TAG,
                     "DAP app failed: %s",
                     esp_err_to_name(result));

            return tcp_dap_send_error(
                socket_fd,
                session,
                request->sequence,
                result == ESP_ERR_INVALID_STATE ? EDAP_ERROR_BAD_STATE : EDAP_ERROR_INTERNAL);
        }

        if (result != ESP_ERR_INVALID_ARG ||
            response[0] != 0xFFU ||
            response_len != 1U)
        {
            ESP_LOGE(TAG,
                     "DAP execution failed: %s",
                     esp_err_to_name(result));

            return tcp_dap_send_error(
                socket_fd,
                session,
                request->sequence,
                result == ESP_ERR_INVALID_STATE ? EDAP_ERROR_BAD_STATE : EDAP_ERROR_INTERNAL);
        }
    }
    if (response_len == 0U ||
        response_len > DAP_PACKET_SIZE)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_INTERNAL);
    }
    memcpy(session->cached_response,
           response,
           DAP_PACKET_SIZE);

    session->cached_sequence = request->sequence;
    session->cached_request_crc = request->received_crc;

    session->cached_response_valid_len =
        (uint16_t)response_len;

    session->response_cached = true;
    
    session->expected_sequence++;

    if (session->expected_sequence == 0U)
    {
        session->expected_sequence = 1U;
    }

     return tcp_dap_send_cached_response(
        socket_fd,
        session);
}

static bool tcp_dap_handle_ping(int socket_fd, tcp_dap_session_t *session, const edap_frame_t *request)
{
    if (session->hello_done &&
        request->session_id != session->session_id)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_SESSION);
    }

    if (request->payload_len != 0U ||
        request->valid_len != 0U)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_PAYLOAD);
    }

    return tcp_dap_send_frame(
        socket_fd,
        EDAP_MSG_PONG,
        EDAP_FLAG_RESPONSE,
        session->session_id,
        request->sequence,
        NULL,
        0U,
        0U); 
}

static bool tcp_dap_handle_frame(int socket_fd, tcp_dap_session_t *session, const edap_frame_t *request)
{
     if (request->flags != 0U)
    {
        return tcp_dap_send_error(
            socket_fd,
            session,
            request->sequence,
            EDAP_ERROR_BAD_FRAME);
    }

     switch (request->type)
    {
        case EDAP_MSG_HELLO:
            return tcp_dap_handle_hello(
                socket_fd,
                session,
                request);

        case EDAP_MSG_ACQUIRE:
            return tcp_dap_handle_acquire(
                socket_fd,
                session,
                request);

        case EDAP_MSG_RELEASE:
            return tcp_dap_handle_release(
                socket_fd,
                session,
                request);

        case EDAP_MSG_DAP_REQUEST:
            return tcp_dap_handle_request(
                socket_fd,
                session,
                request);

        case EDAP_MSG_PING:
            return tcp_dap_handle_ping(
                socket_fd,
                session,
                request);

        default:
            return tcp_dap_send_error(
                socket_fd,
                session,
                request->sequence,
                EDAP_ERROR_BAD_FRAME);
    }

}

static void tcp_dap_client_task(int socket_fd)
{
    tcp_dap_session_t session = {0};

    ESP_LOGI(TAG, "TCP client connected");

    while(true)
    {
        edap_frame_t request = {0};

        tcp_dap_recv_result_t result = tcp_dap_receive_frame(socket_fd, &request);

        if(result == TCP_DAP_RECV_CLOSED)
        {
            ESP_LOGI(TAG, "TCP client disconnected");

            break;
        }

        if(result == TCP_DAP_RECV_BAD_HEADER)
        {
            ESP_LOGW(TAG, "Closing connection: bad header");

            break;
        }

        if(result == TCP_DAP_RECV_BAD_CRC)
        {
            if(!tcp_dap_send_error(socket_fd, &session, request.sequence, EDAP_ERROR_BAD_CRC))
            {
                break;
            }
            continue;
        }

        if(!tcp_dap_handle_frame(socket_fd, &session, &request))
        {
            ESP_LOGW(TAG, "Failed to handle frame");
            break;
        }
    }
    /* 客户端断开时必须释放 DAP 核心所有权。 */
    if (session.acquired)
    {
        const esp_err_t release_result = app_dap_release(tcp_dap_owner(&session));
        if (release_result != ESP_OK)
        {
            ESP_LOGW(TAG, "DAP owner cleanup failed: %s",
                     esp_err_to_name(release_result));
        }
    }

    session.acquired = false;
    session.hello_done = false;
    session.response_cached = false;

    shutdown(socket_fd, SHUT_RDWR);
    close(socket_fd);

    ESP_LOGI(TAG, "Client session cleaned");
}

static void tcp_dap_server_task(void *argument)
{
    (void)argument;

    int listen_fd = -1;

    struct sockaddr_in server_addr = {0};

    listen_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);

    if(listen_fd < 0)
    {
        ESP_LOGE(TAG, "socket() failed, errno=%d", errno);

        tcp_dap_server_started = false;

        vTaskDelete(NULL);
        return;
    }

    int reuse = 1;

    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(TCP_DAP_SERVER_PORT);
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if(bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
    {
        ESP_LOGE(TAG, "bind() failed, errno=%d", errno);

        close(listen_fd);

        tcp_dap_server_started = false;

        vTaskDelete(NULL);
        return;
    }

    if(listen(listen_fd, TCP_DAP_LISTEN_BACKLOG) < 0)
    {
        ESP_LOGE(TAG, "listen() failed,errno=%d", errno);

        close(listen_fd);

        tcp_dap_server_started = false;

        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "Listening on port %u", (unsigned)TCP_DAP_SERVER_PORT);

    while(true)
    {
        struct sockaddr_in client_addr = {0};
        socklen_t addr_len = sizeof(client_addr);

        int client_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &addr_len);

        if(client_fd <0)
        {
            if(errno == EINTR)
            {
                continue;
            }

            ESP_LOGE(TAG, "accept() failed,errno=%d", errno);

            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        ESP_LOGI(TAG,
                 "Accepted client: %s",
                 inet_ntoa(client_addr.sin_addr));

        if (!tcp_dap_configure_client_socket(client_fd))
        {
            close(client_fd);
            continue;
        }

        tcp_dap_client_task(client_fd);
    }

    close(listen_fd);

    tcp_dap_server_started = false;

    vTaskDelete(NULL);
}

esp_err_t tcp_dap_server_start(void)
{
    if (tcp_dap_server_started)
    {
        return ESP_OK;
    }

    /*
     * 必须先初始化 DAP App。
     */
    if (!app_dap_is_ready())
    {
        ESP_LOGE(TAG, "DAP App is not ready");

        return ESP_ERR_INVALID_STATE;
    }

    BaseType_t result = xTaskCreate(
        tcp_dap_server_task,
        "tcp_dap_server",
        TCP_DAP_TASK_STACK_SIZE,
        NULL,
        TCP_DAP_TASK_PRIORITY,
        NULL);

    if (result != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create TCP DAP task");

        return ESP_ERR_NO_MEM;
    }

    tcp_dap_server_started = true;

    return ESP_OK;
}
