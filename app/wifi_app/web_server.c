#include "web_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_wifi_types.h"
#include "esp_err.h"

#include "wifi_manager.h"

/* ======================== 配置参数 ======================== */

#define WEB_SERVER_TAG             "web_server"

#define WEB_FORM_BODY_MAX_LEN      384U
#define WEB_SCAN_MAX_APS           16U
#define WEB_SCAN_JSON_SIZE         4096U
#define WEB_JSON_BUFFER_SIZE       512U

/* ======================== 模块内部变量 ======================== */

static httpd_handle_t s_server = NULL;


/* ============================================================
 * 1. HTML 配网页面
 * ============================================================ */

static const char s_index_html[] =
"<!doctype html>"
"<html lang='zh-CN'>"
"<head>"
"<meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>ESP32-DAP 配网</title>"

"<style>"
"body{"
"font-family:Arial,'Microsoft YaHei',sans-serif;"
"max-width:680px;"
"margin:28px auto;"
"padding:0 16px;"
"color:#222;"
"background:#f5f7fa;"
"}"

".card{"
"background:#fff;"
"padding:22px;"
"border-radius:12px;"
"box-shadow:0 2px 12px #0001;"
"margin-bottom:16px;"
"}"

"h2{margin-top:0}"

"label{"
"display:block;"
"margin:14px 0 6px;"
"}"

"input,select,button{"
"box-sizing:border-box;"
"width:100%;"
"padding:11px;"
"border:1px solid #ccd2da;"
"border-radius:7px;"
"font-size:16px;"
"}"

"button{"
"border:0;"
"background:#1769e0;"
"color:white;"
"margin-top:12px;"
"cursor:pointer;"
"}"

"button.secondary{background:#596579}"

"button:disabled{"
"opacity:.6;"
"cursor:not-allowed;"
"}"

".muted{"
"color:#687386;"
"font-size:14px;"
"}"

".status{"
"white-space:pre-wrap;"
"line-height:1.7;"
"}"
"</style>"
"</head>"

"<body>"

"<div class='card'>"
"<h2>ESP32-DAP 网络配置</h2>"

"<p class='muted'>"
"选择 Wi-Fi 并提交。"
"设备连接成功并获取 IP 后，页面状态会更新。"
"</p>"

"<button class='secondary' id='scanBtn' type='button'>"
"扫描 Wi-Fi"
"</button>"

"<label for='networks'>扫描结果</label>"

"<select id='networks'>"
"<option value=''>请先扫描，或手动输入 SSID</option>"
"</select>"

"<label for='ssid'>Wi-Fi 名称（SSID）</label>"

"<input id='ssid' maxlength='32' "
"autocomplete='off' placeholder='输入 Wi-Fi 名称'>"

"<label for='password'>Wi-Fi 密码</label>"

"<input id='password' type='password' maxlength='64' "
"autocomplete='new-password' placeholder='输入密码'>"

"<button id='connectBtn' type='button'>"
"保存并连接"
"</button>"

"<p id='message' class='muted'></p>"
"</div>"

"<div class='card'>"
"<h2>设备状态</h2>"

"<div id='status' class='status'>"
"正在读取状态..."
"</div>"

"<button class='secondary' id='refreshBtn' type='button'>"
"刷新状态"
"</button>"
"</div>"

"<script>"

"const $ = id => document.getElementById(id);"

/* 统一处理 HTTP 请求和 JSON 响应 */
"async function api(url,opts){"
"const r=await fetch(url,opts);"
"const t=await r.text();"
"let j;"
"try{j=JSON.parse(t);}"
"catch(e){throw new Error('服务器返回了无法解析的数据');}"
"if(!r.ok||j.ok===false)"
"throw new Error(j.error||('HTTP '+r.status));"
"return j;"
"}"

/* 查询设备状态 */
"async function refresh(){"
"try{"
"const s=await api('/api/status');"
"$('status').textContent="
"'状态：'+s.state+'\\n'+"
"'已连接：'+(s.connected?'是':'否')+'\\n'+"
"'SoftAP：'+(s.softap?'开启':'关闭')+'\\n'+"
"'STA IP：'+(s.ip||'无')+'\\n'+"
"'断开原因：'+s.reason+'\\n'+"
"'重试次数：'+s.retry_count;"
"}catch(e){"
"$('status').textContent='读取失败：'+e.message;"
"}"
"}"

/* 扫描 Wi-Fi */
"async function scan(){"
"const b=$('scanBtn');"
"b.disabled=true;"
"$('message').textContent='正在扫描...';"

"try{"
"const j=await api('/api/networks');"
"const sel=$('networks');"
"sel.replaceChildren();"

"if(!j.networks.length){"
"const o=document.createElement('option');"
"o.textContent='未发现网络';"
"o.value='';"
"sel.append(o);"
"}"

"for(const n of j.networks){"
"const o=document.createElement('option');"
"o.value=n.ssid;"
"o.textContent=n.ssid+' ('+n.rssi+' dBm)'"
"+(n.auth?' 🔒':'');"
"sel.append(o);"
"}"

"$('message').textContent="
"'扫描完成：'+j.networks.length+' 个网络';"

"}catch(e){"
"$('message').textContent='扫描失败：'+e.message;"
"}finally{"
"b.disabled=false;"
"}"
"}"

/* 选择扫描结果后自动填充 SSID */
"$('networks').addEventListener('change',()=>{"
"if($('networks').value)"
"$('ssid').value=$('networks').value;"
"});"

/* 注册按钮事件 */
"$('scanBtn').addEventListener('click',scan);"
"$('refreshBtn').addEventListener('click',refresh);"

/* 提交 Wi-Fi 配置 */
"$('connectBtn').addEventListener('click',async()=>{"

"const ssid=$('ssid').value;"
"const password=$('password').value;"

"if(!ssid.trim()){"
"$('message').textContent='请填写 SSID';"
"return;"
"}"

"const b=$('connectBtn');"
"b.disabled=true;"
"$('message').textContent='正在提交配置...';"

"try{"

"await api('/api/wifi',{"
"method:'POST',"
"headers:{'Content-Type':'application/x-www-form-urlencoded'},"
"body:'ssid='+encodeURIComponent(ssid)"
"+'&password='+encodeURIComponent(password)"
"});"

"$('message').textContent='配置已提交，正在连接...';"
"setTimeout(refresh,1000);"

"}catch(e){"
"$('message').textContent='提交失败：'+e.message;"
"}finally{"
"b.disabled=false;"
"}"

"});"

/* 页面加载后读取状态，之后每 3 秒刷新 */
"refresh();"
"setInterval(refresh,3000);"

"</script>"
"</body>"
"</html>";


/* ============================================================
 * 2. HTTP / JSON 辅助函数
 * ============================================================ */

/**
 * @brief 发送 JSON 响应
 */
static esp_err_t send_json(httpd_req_t *req,
                           const char *json)
{
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    return httpd_resp_sendstr(req, json);
}


/**
 * @brief 发送 JSON 错误响应
 *
 * message 必须是固定字符串，不能直接传入未经转义的用户输入。
 */
static esp_err_t send_json_error(httpd_req_t *req,
                                 const char *message,
                                 const char *status)
{
    char body[WEB_JSON_BUFFER_SIZE];

    snprintf(body,
             sizeof(body),
             "{\"ok\":false,\"error\":\"%s\"}",
             message);

    httpd_resp_set_status(req, status);

    return send_json(req, body);
}


/**
 * @brief 将 Wi-Fi 状态枚举转换为字符串
 */
static const char *state_to_string(wifi_manager_state_t state)
{
    return wifi_manager_state_name(state);
}


/**
 * @brief 将字符串追加到 JSON 字符串中，并处理特殊字符
 *
 * 例如：
 * 原始字符串：abc"def
 * JSON 字符串：abc\"def
 */
static bool json_append_escaped(char *dst,
                                size_t dst_size,
                                size_t *used,
                                const char *src)
{
    if (dst == NULL ||
        used == NULL ||
        src == NULL)
    {
        return false;
    }

    for (const unsigned char *p =
             (const unsigned char *)src;
         *p != '\0';
         ++p)
    {
        char piece[7];
        size_t piece_len = 0;

        switch (*p)
        {
            case '\"':
                piece[0] = '\\';
                piece[1] = '\"';
                piece_len = 2;
                break;

            case '\\':
                piece[0] = '\\';
                piece[1] = '\\';
                piece_len = 2;
                break;

            case '\b':
                piece[0] = '\\';
                piece[1] = 'b';
                piece_len = 2;
                break;

            case '\f':
                piece[0] = '\\';
                piece[1] = 'f';
                piece_len = 2;
                break;

            case '\n':
                piece[0] = '\\';
                piece[1] = 'n';
                piece_len = 2;
                break;

            case '\r':
                piece[0] = '\\';
                piece[1] = 'r';
                piece_len = 2;
                break;

            case '\t':
                piece[0] = '\\';
                piece[1] = 't';
                piece_len = 2;
                break;

            default:
                if (*p < 0x20)
                {
                    snprintf(piece,
                             sizeof(piece),
                             "\\u%04x",
                             *p);

                    piece_len = 6;
                }
                else
                {
                    piece[0] = (char)*p;
                    piece_len = 1;
                }
                break;
        }

        if (*used + piece_len + 1U > dst_size)
        {
            return false;
        }

        memcpy(dst + *used, piece, piece_len);
        *used += piece_len;

        dst[*used] = '\0';
    }

    return true;
}


/**
 * @brief 将十六进制字符转换为数值
 */
static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }

    if (c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }

    if (c >= 'A' && c <= 'F')
    {
        return c - 'A' + 10;
    }

    return -1;
}


/**
 * @brief URL 解码
 *
 * '+'   -> 空格
 * '%20' -> 空格
 * '%2B' -> '+'
 */
static bool form_url_decode(const char *src,
                            char *dst,
                            size_t dst_size)
{
    size_t out = 0;

    if (src == NULL ||
        dst == NULL ||
        dst_size == 0U)
    {
        return false;
    }

    while (*src != '\0')
    {
        unsigned char value;

        if (*src == '+')
        {
            value = ' ';
            ++src;
        }
        else if (*src == '%')
        {
            int hi;
            int lo;

            if (src[1] == '\0' ||
                src[2] == '\0')
            {
                return false;
            }

            hi = hex_value(src[1]);
            lo = hex_value(src[2]);

            if (hi < 0 || lo < 0)
            {
                return false;
            }

            value = (unsigned char)((hi << 4) | lo);
            src += 3;
        }
        else
        {
            value = (unsigned char)*src++;
        }

        /*
         * 当前按 C 字符串处理，不允许解码出内嵌 NUL。
         */
        if (value == '\0' ||
            out + 1U >= dst_size)
        {
            return false;
        }

        dst[out++] = (char)value;
    }

    dst[out] = '\0';

    return true;
}


/**
 * @brief 从 URL 编码表单中提取指定字段
 *
 * 例如：
 * ssid=MyWiFi&password=12345678
 */
static bool form_get_value(const char *body,
                           const char *wanted_key,
                           char *value,
                           size_t value_size)
{
    const char *item = body;
    size_t key_len = strlen(wanted_key);

    while (*item != '\0')
    {
        const char *end = strchr(item, '&');

        size_t item_len = end
                        ? (size_t)(end - item)
                        : strlen(item);

        const char *equal =
            memchr(item, '=', item_len);

        if (equal != NULL &&
            (size_t)(equal - item) == key_len &&
            memcmp(item, wanted_key, key_len) == 0)
        {
            size_t encoded_len =
                item_len - key_len - 1U;

            char encoded[WEB_FORM_BODY_MAX_LEN + 1U];

            if (encoded_len >= sizeof(encoded))
            {
                return false;
            }

            memcpy(encoded,
                   equal + 1,
                   encoded_len);

            encoded[encoded_len] = '\0';

            return form_url_decode(encoded,
                                   value,
                                   value_size);
        }

        if (end == NULL)
        {
            break;
        }

        item = end + 1;
    }

    return false;
}


/* ============================================================
 * 3. GET /
 *
 * 返回网页
 * ============================================================ */

static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");

    httpd_resp_set_hdr(req,
                       "Cache-Control",
                       "no-store");

    return httpd_resp_send(req,
                           s_index_html,
                           HTTPD_RESP_USE_STRLEN);
}


/* ============================================================
 * 4. GET /api/status
 *
 * 查询 Wi-Fi 状态
 * ============================================================ */

static esp_err_t status_handler(httpd_req_t *req)
{
    wifi_manager_status_t status = {0};
    char body[WEB_JSON_BUFFER_SIZE];

    esp_err_t err =
        wifi_manager_get_status(&status);

    if (err != ESP_OK)
    {
        return send_json_error(
            req,
            "无法获取 Wi-Fi 状态",
            "500 Internal Server Error");
    }

    snprintf(body,
             sizeof(body),
             "{"
                 "\"ok\":true,"
                 "\"state\":\"%s\","
                 "\"connected\":%s,"
                 "\"softap\":%s,"
                 "\"ip\":\"%s\","
                 "\"reason\":%ld,"
                 "\"retry_count\":%lu"
             "}",
             state_to_string(status.state),
             status.sta_connected ? "true" : "false",
             status.softap_active ? "true" : "false",
             status.ip_address,
             (long)status.disconnect_reason,
             (unsigned long)status.retry_count);

    return send_json(req, body);
}


/* ============================================================
 * 5. POST /api/wifi
 *
 * 接收网页提交的 SSID 和密码
 * ============================================================ */

static esp_err_t credentials_handler(httpd_req_t *req)
{
    char body[WEB_FORM_BODY_MAX_LEN + 1U];

    char ssid[33] = {0};
    char password[65] = {0};

    int remaining = req->content_len;
    size_t received = 0;

    /*
     * 先检查 HTTP body 长度，避免接收超出缓冲区的数据。
     */
    if (remaining <= 0 ||
        (size_t)remaining > WEB_FORM_BODY_MAX_LEN)
    {
        return send_json_error(
            req,
            "请求内容长度无效",
            "400 Bad Request");
    }

    /*
     * HTTP 请求体可能分多次到达，
     * 因此需要循环接收，不能假设一次 recv 就收完。
     */
    while (remaining > 0)
    {
        int ret = httpd_req_recv(
            req,
            body + received,
            (size_t)remaining);

        if (ret == HTTPD_SOCK_ERR_TIMEOUT)
        {
            continue;
        }

        if (ret <= 0)
        {
            return send_json_error(
                req,
                "接收请求数据失败",
                "400 Bad Request");
        }

        received += (size_t)ret;
        remaining -= ret;
    }

    body[received] = '\0';

    /*
     * 解析表单字段。
     */
    if (!form_get_value(body,
                        "ssid",
                        ssid,
                        sizeof(ssid)) ||
        !form_get_value(body,
                        "password",
                        password,
                        sizeof(password)) ||
        ssid[0] == '\0')
    {
        return send_json_error(
            req,
            "SSID 或密码格式无效",
            "400 Bad Request");
    }

    /*
     * Web Server 不直接操作 Wi-Fi Driver，
     * 将凭据提交给 Manager 处理。
     */
    esp_err_t err =
        wifi_manager_submit_credentials(
            ssid,
            password);

    if (err != ESP_OK)
    {
        ESP_LOGE(
            WEB_SERVER_TAG,
            "提交 Wi-Fi 凭据失败: %s",
            esp_err_to_name(err));

        return send_json_error(
            req,
            "提交 Wi-Fi 配置失败",
            "500 Internal Server Error");
    }

    ESP_LOGI(
        WEB_SERVER_TAG,
        "已提交 Wi-Fi 凭据，SSID='%s'",
        ssid);

    return send_json(
        req,
        "{\"ok\":true,\"message\":\"credentials submitted\"}");
}


/* ============================================================
 * 6. GET /api/networks
 *
 * 扫描附近 Wi-Fi
 * ============================================================ */

static esp_err_t networks_handler(httpd_req_t *req)
{
    wifi_ap_record_t records[WEB_SCAN_MAX_APS];

    uint16_t count = WEB_SCAN_MAX_APS;

    esp_err_t err;

    char *json = NULL;
    size_t used = 0;

    memset(records, 0, sizeof(records));

    /*
     * 通过 Manager 扫描。
     * Web Server 不直接调用 esp_wifi_scan_start()。
     */
    err = wifi_manager_scan(records, &count);

    if (err != ESP_OK)
    {
        if (err == ESP_ERR_INVALID_STATE)
        {
            return send_json_error(
                req,
                "当前 Wi-Fi 状态不允许扫描",
                "409 Conflict");
        }

        ESP_LOGE(
            WEB_SERVER_TAG,
            "Wi-Fi 扫描失败: %s",
            esp_err_to_name(err));

        return send_json_error(
            req,
            "Wi-Fi 扫描失败",
            "500 Internal Server Error");
    }

    json = calloc(1, WEB_SCAN_JSON_SIZE);

    if (json == NULL)
    {
        return send_json_error(
            req,
            "内存不足",
            "500 Internal Server Error");
    }

    int n = snprintf(
        json,
        WEB_SCAN_JSON_SIZE,
        "{\"ok\":true,\"networks\":[");

    if (n < 0 ||
        (size_t)n >= WEB_SCAN_JSON_SIZE)
    {
        free(json);

        return send_json_error(
            req,
            "JSON 缓冲区不足",
            "500 Internal Server Error");
    }

    used = (size_t)n;

    for (uint16_t i = 0; i < count; ++i)
    {
        char ssid[33];

        size_t ssid_len = strnlen(
            (const char *)records[i].ssid,
            sizeof(records[i].ssid));

        memcpy(ssid,
               records[i].ssid,
               ssid_len);

        ssid[ssid_len] = '\0';

        /*
         * 先写入当前网络对象的开头。
         */
        n = snprintf(
            json + used,
            WEB_SCAN_JSON_SIZE - used,
            "%s{\"ssid\":\"",
            (i == 0U) ? "" : ",");

        if (n < 0 ||
            (size_t)n >= WEB_SCAN_JSON_SIZE - used)
        {
            goto json_full;
        }

        used += (size_t)n;

        /*
         * SSID 可能含有引号、反斜杠等字符，
         * 必须进行 JSON 转义。
         */
        if (!json_append_escaped(
                json,
                WEB_SCAN_JSON_SIZE,
                &used,
                ssid))
        {
            goto json_full;
        }

        /*
         * 追加信号强度和是否需要密码。
         */
        n = snprintf(
            json + used,
            WEB_SCAN_JSON_SIZE - used,
            "\",\"rssi\":%d,\"auth\":%s}",
            (int)records[i].rssi,
            records[i].authmode == WIFI_AUTH_OPEN
                ? "false"
                : "true");

        if (n < 0 ||
            (size_t)n >= WEB_SCAN_JSON_SIZE - used)
        {
            goto json_full;
        }

        used += (size_t)n;
    }

    n = snprintf(
        json + used,
        WEB_SCAN_JSON_SIZE - used,
        "]}");

    if (n < 0 ||
        (size_t)n >= WEB_SCAN_JSON_SIZE - used)
    {
        goto json_full;
    }

    httpd_resp_set_type(
        req,
        "application/json; charset=utf-8");

    httpd_resp_set_hdr(
        req,
        "Cache-Control",
        "no-store");

    err = httpd_resp_send(
        req,
        json,
        HTTPD_RESP_USE_STRLEN);

    free(json);

    return err;

json_full:

    free(json);

    return send_json_error(
        req,
        "扫描结果过大",
        "500 Internal Server Error");
}


/* ============================================================
 * 7. 启动 HTTP Server
 * ============================================================ */

esp_err_t web_server_start(void)
{
    if (s_server != NULL)
    {
        /* 已启动，避免重复创建 */
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    esp_err_t err;

    /*
     * 使用默认 HTTP Server 配置。
     */
    err = httpd_start(&s_server, &config);

    if (err != ESP_OK)
    {
        s_server = NULL;

        ESP_LOGE(
            WEB_SERVER_TAG,
            "HTTP Server 启动失败: %s",
            esp_err_to_name(err));

        return err;
    }

    /*
     * 注册网页和 API。
     */
    const httpd_uri_t root_uri = {
        .uri      = "/",
        .method   = HTTP_GET,
        .handler  = root_handler,
        .user_ctx = NULL
    };

    const httpd_uri_t status_uri = {
        .uri      = "/api/status",
        .method   = HTTP_GET,
        .handler  = status_handler,
        .user_ctx = NULL
    };

    const httpd_uri_t wifi_uri = {
        .uri      = "/api/wifi",
        .method   = HTTP_POST,
        .handler  = credentials_handler,
        .user_ctx = NULL
    };

    const httpd_uri_t networks_uri = {
        .uri      = "/api/networks",
        .method   = HTTP_GET,
        .handler  = networks_handler,
        .user_ctx = NULL
    };

    err = httpd_register_uri_handler(
        s_server,
        &root_uri);

    if (err == ESP_OK)
    {
        err = httpd_register_uri_handler(
            s_server,
            &status_uri);
    }

    if (err == ESP_OK)
    {
        err = httpd_register_uri_handler(
            s_server,
            &wifi_uri);
    }

    if (err == ESP_OK)
    {
        err = httpd_register_uri_handler(
            s_server,
            &networks_uri);
    }

    /*
     * 任意一个 URI 注册失败，都停止服务并返回错误。
     */
    if (err != ESP_OK)
    {
        ESP_LOGE(
            WEB_SERVER_TAG,
            "URI 注册失败: %s",
            esp_err_to_name(err));

        httpd_stop(s_server);
        s_server = NULL;

        return err;
    }

    ESP_LOGI(
        WEB_SERVER_TAG,
        "HTTP Server 已启动，端口 %d",
        config.server_port);

    return ESP_OK;
}


/* ============================================================
 * 8. 停止 HTTP Server
 * ============================================================ */

void web_server_stop(void)
{
    if (s_server == NULL)
    {
        return;
    }

    httpd_stop(s_server);

    s_server = NULL;

    ESP_LOGI(
        WEB_SERVER_TAG,
        "HTTP Server 已停止");
}