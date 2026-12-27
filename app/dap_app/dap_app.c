#include "dap_app.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define DAP_APP_QUEUE_DEPTH      8U
#define DAP_APP_STACK_SIZE       4096U
#define DAP_APP_PRIORITY         7U

typedef struct
{
    const uint8_t *request;
    size_t request_len;

    uint8_t *response;
    size_t response_capacity;
    size_t *response_len;

    esp_err_t *result;

    SemaphoreHandle_t complete;

} dap_app_job_t;

static QueueHandle_t dap_app_queue = NULL;

static bool dap_app_ready = false;
static  bool dap_app_validate_command(const uint8_t *packet, size_t packet_len,
                                   size_t *request_len, size_t *response_len, unsigned depth)
{
    if(packet ==NULL || packet_len == 0u || request_len == NULL || response_len == NULL || depth > 4U)
    {
        return false;
    }

    const uint8_t command = packet[0];

    size_t consumed = 1u;
    size_t response = 2u;

    switch (command)
    {
        case ID_DAP_Info:

            consumed = 2U;
            response = DAP_PACKET_SIZE;

            break;


        case ID_DAP_HostStatus:

            consumed = 3U;

            break;


        case ID_DAP_Connect:

            consumed = 2U;

            break;


        case ID_DAP_Disconnect:

            break;


        case ID_DAP_TransferConfigure:

            consumed = 6U;

            break;


        case ID_DAP_TransferAbort:

            break;


        case ID_DAP_Delay:

            consumed = 3U;

            break;


        case ID_DAP_ResetTarget:

            response = 3U;

            break;


        case ID_DAP_SWJ_Pins:

            consumed = 6U;

            break;


        case ID_DAP_SWJ_Clock:

            consumed = 5U;

            break;


        case ID_DAP_SWJ_Sequence:
        {
            if (packet_len < 2U)
            {
                return false;
            }

            const size_t bit_count =
                packet[1] == 0U ? 256U : packet[1];

            consumed =
                2U + (bit_count + 7U) / 8U;

            break;
        }

        case ID_DAP_SWD_Configure:
            consumed = 2U;
            break;
        
        case ID_DAP_SWD_Sequence:
        {
            if(packet_len < 2u)
            {
                return false;
            }

            size_t offset = 2U;

            response = 2U;

             for(uint8_t n = packet[1]; n != 0U; --n)
             {
                if(offset >= packet_len)
                {
                    return false;
                }

                const uint8_t info = packet[offset++];

                const size_t bit_count = (info & SWD_SEQUENCE_CLK) ==0U ? 64U : (size_t)(info & SWD_SEQUENCE_CLK);

                const size_t data_len = (bit_count + 7U) / 8U;

                if((info & SWD_SEQUENCE_DIN) != 0U)
                {
                    response += data_len;
                }
                else
                {
                    if(offset + data_len > packet_len)
                    {
                        return false;
                    }

                    offset += data_len;
                }

                if(response > DAP_PACKET_SIZE)
                {
                    return false;
                }
             }
             consumed = offset;

             break;
        }

        case ID_DAP_Transfer:
        {
            if(packet_len < 3U)
            {
                return false;
            }

            size_t offset =3U;

            response = 3U;

            for (uint8_t n = packet[2]; n != 0U; --n)
            {
                if (offset >= packet_len)
                {
                    return false;
                }

                const uint8_t transfer = packet[offset++];

                if ((transfer & DAP_TRANSFER_RnW) != 0U)
                {
                    if ((transfer & DAP_TRANSFER_MATCH_VALUE) != 0U)
                    {
                        if (offset + 4U > packet_len)
                        {
                            return false;
                        }

                        offset += 4U;
                    }

                    response += 4U;
                }
                else
                {
                    if (offset + 4U > packet_len)
                    {
                        return false;
                    }

                    offset += 4U;
                }

                if ((transfer & DAP_TRANSFER_TIMESTAMP) != 0U)
                {
                    response += 4U;
                }

                if (response > DAP_PACKET_SIZE)
                {
                    return false;
                }
            }

            consumed = offset;

            break;
        
        }
        case ID_DAP_TransferBlock:
        {
            if (packet_len < 5U)
            {
                return false;
            }

            const size_t count =
                (size_t)packet[2] |
                ((size_t)packet[3] << 8);

            const bool read =
                (packet[4] & DAP_TRANSFER_RnW) != 0U;

            consumed =
                5U + (read ? 0U : count * 4U);

            response =
                4U + (read ? count * 4U : 0U);

            if (count == 0U ||
                consumed > DAP_PACKET_SIZE ||
                response > DAP_PACKET_SIZE)
            {
                return false;
            }

            break;
        }

        case ID_DAP_WriteABORT:

            consumed = 6U;

            break;
        
         case ID_DAP_ExecuteCommands:
        {
            if (depth != 0U || packet_len < 2U)
            {
                return false;
            }

            size_t offset = 2U;

            response = 2U;

            for (uint8_t n = packet[1]; n != 0U; --n)
            {
                size_t child_request = 0U;
                size_t child_response = 0U;

                if (offset >= packet_len ||
                    !dap_app_validate_command(
                        packet + offset,
                        packet_len - offset,
                        &child_request,
                        &child_response,
                        depth + 1U))
                {
                    return false;
                }

                offset += child_request;

                response += child_response;

                if (response > DAP_PACKET_SIZE)
                {
                    return false;
                }
            }

            consumed = offset;

            break;
        }


        /*
         * 当前工程暂时只实现 SWD。
         *
         * JTAG 后续如果需要，再扩展。
         */
        case ID_DAP_JTAG_Sequence:
        case ID_DAP_JTAG_Configure:
        case ID_DAP_JTAG_IDCODE:

            return false;


        default:

            break;   
    } 

    if(consumed > packet_len || consumed > DAP_PACKET_SIZE || response > DAP_PACKET_SIZE)
    {
        return false;
    }

    *request_len = consumed;
    *response_len = response;

    return true;
}

static esp_err_t dap_app_execute_packet(const uint8_t *request, size_t request_len,
                                    uint8_t *response, size_t response_capacity, size_t *response_len)
{
    size_t consumed = 0U;
    size_t expected_response = 0U;

    if(request == NULL || response == NULL || response_len ==NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if(response_capacity < DAP_PACKET_SIZE)
    {
        return ESP_ERR_INVALID_SIZE;
    }

    memset(response, 0, DAP_PACKET_SIZE);

    if(!dap_app_validate_command(request, request_len, &consumed, &expected_response, 0U))
    {
        response[0] = ID_DAP_Invalid;

        *response_len = 1U;

        return ESP_ERR_INVALID_ARG;
    }

    (void)consumed;
    (void)expected_response;

    const uint32_t lengths = DAP_ExecuteCommand(request, response);

    const size_t actual_request_len = (uint16_t)(lengths >> 16);
    const size_t actual_response_len = (uint16_t)lengths;

    if(actual_request_len != consumed ||
       actual_response_len == 0U ||
       actual_response_len > expected_response ||
       actual_response_len > response_capacity)
    {
        memset(response, 0, DAP_PACKET_SIZE);

        response[0] = ID_DAP_Invalid;

        *response_len = 1U;

        return ESP_FAIL;
    }

    *response_len = actual_response_len;

    return ESP_OK;
}

static void dap_app_task(void *argument)
{
    (void)argument;

    dap_app_job_t job;

    while(true)
    {
        if(xQueueReceive(dap_app_queue, &job, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }

        /* 会话归属和互斥由 app.c 管理，本任务只执行已校验的命令。 */
        *job.response_len = 0U;
        *job.result = dap_app_execute_packet(
            job.request, job.request_len, job.response,
            job.response_capacity, job.response_len);

        xSemaphoreGive(job.complete);
    }
}

esp_err_t dap_app_init(void)
{
    if(dap_app_ready)
    {
        return ESP_OK;
    }

    dap_app_queue = xQueueCreate(DAP_APP_QUEUE_DEPTH, sizeof(dap_app_job_t));

    if(dap_app_queue == NULL)
    {
        return ESP_ERR_NO_MEM;
    }

    DAP_Setup();

    if(xTaskCreate(dap_app_task, "dap_app", DAP_APP_STACK_SIZE, NULL, DAP_APP_PRIORITY, NULL) != pdPASS)
    {
        vQueueDelete(dap_app_queue);

        dap_app_queue = NULL;

        return ESP_ERR_NO_MEM;
    }

    dap_app_ready = true;
    return ESP_OK;
}

bool dap_app_is_ready(void)
{
    return dap_app_ready;
}

static esp_err_t dap_app_submit_job(dap_app_job_t *job)
{
    if (!dap_app_is_ready())
    {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = ESP_FAIL;
    StaticSemaphore_t completion_storage;

    job->result = &result;
    job->complete = xSemaphoreCreateBinaryStatic(&completion_storage);
    if (job->complete == NULL)
    {
        return ESP_ERR_NO_MEM;
    }

    if (xQueueSend(dap_app_queue, job, 0) != pdTRUE)
    {
        return ESP_ERR_TIMEOUT;
    }

    /* job 中的缓冲区和同步对象属于调用者，必须等到任务执行完再返回。 */
    if (xSemaphoreTake(job->complete, portMAX_DELAY) != pdTRUE)
    {
        return ESP_FAIL;
    }

    return result;
}

esp_err_t dap_app_execute(const uint8_t *request, size_t request_len,
                          uint8_t *response, size_t response_capacity,
                          size_t *response_len)
{
    if (response_len != NULL)
    {
        *response_len = 0U;
    }

    if (request == NULL || request_len == 0U || request_len > DAP_PACKET_SIZE ||
        response == NULL || response_len == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (response_capacity < DAP_PACKET_SIZE)
    {
        return ESP_ERR_INVALID_SIZE;
    }

    dap_app_job_t job = {
        .request = request,
        .request_len = request_len,
        .response = response,
        .response_capacity = response_capacity,
        .response_len = response_len,
    };
    return dap_app_submit_job(&job);
}
