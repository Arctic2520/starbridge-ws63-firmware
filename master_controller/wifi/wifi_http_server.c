/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi HTTP server — real lwIP socket implementation.
 *              Based on PWM/motor_web_server.c.
 *              Uses http_send_all() for reliable TCP transmission.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "soc_osal.h"
#include "common_def.h"
#include "cmsis_os2.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "tcxo.h"
#include "wifi_http_server.h"
#include "wifi_data_server.h"
#include "wifi_command_server.h"
#include "wifi_main_controller.h"
#include "../control/control_command.h"
#include "../control/remote_light_control.h"
#include "../drivers/sensor_manager.h"
#include "../debug/web_debug.h"
#include "../control/measure_sequence.h"
#include "../protocol/ss928_protocol.h"
#include "../uart/ss928_uart.h"
#include "../sle/node_registry.h"

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_WIFI_HTTP_SERVER_PORT
#define CONFIG_WIFI_HTTP_SERVER_PORT    80
#endif
#ifndef CONFIG_WIFI_HTTP_RECV_BUF_SIZE
#define CONFIG_WIFI_HTTP_RECV_BUF_SIZE  1024
#endif
#ifndef CONFIG_WIFI_HTTP_SEND_BUF_SIZE
#define CONFIG_WIFI_HTTP_SEND_BUF_SIZE  8192
#endif

/* ============================================================================
 * Reliable TCP Send
 * ============================================================================ */

/**
 * @brief Send all data reliably. Loops until all bytes sent or error.
 */
static bool http_send_all(int fd, const char *data, uint32_t len)
{
    uint32_t sent = 0;

    if (data == NULL && len > 0) {
        return false;
    }

    if (len == 0) {
        return true;
    }

    while (sent < len) {
        int ret = send(fd, data + sent, (size_t)(len - sent), 0);
        if (ret <= 0) {
            osal_printk("[HTTP] send failed ret=%d sent=%lu/%lu\r\n",
                        ret,
                        (unsigned long)sent,
                        (unsigned long)len);
            return false;
        }
        sent += (uint32_t)ret;
    }

    return true;
}

/* ============================================================================
 * HTTP Response Helpers
 * ============================================================================ */

static void http_send_response(int client_fd, const char *content_type, const char *body)
{
    char header[256];
    uint32_t body_len = (body == NULL) ? 0 : (uint32_t)strlen(body);

    int hdr_len;
    hdr_len = snprintf(header, sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %lu\r\n"
        "Connection: close\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "\r\n",
        content_type,
        (unsigned long)body_len);

    (void)http_send_all(client_fd, header, (uint32_t)hdr_len);

    if (body != NULL && body_len > 0) {
        (void)http_send_all(client_fd, body, body_len);
    }
}

static void http_send_options(int client_fd)
{
    const char *resp =
        "HTTP/1.1 200 OK\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Content-Length: 0\r\n"
        "Connection: close\r\n"
        "\r\n";

    (void)http_send_all(client_fd, resp, (uint32_t)strlen(resp));
}

static void http_send_error(int client_fd, int code, const char *msg)
{
    char body[160];
    char header[256];

    snprintf(body, sizeof(body),
             "{\"ok\":false,\"error\":\"%s\"}",
             msg ? msg : "error");

    const char *code_str = "400 Bad Request";
    if (code == 404) {
        code_str = "404 Not Found";
    } else if (code == 500) {
        code_str = "500 Internal Server Error";
    }

    int hdr_len;
    hdr_len = snprintf(header, sizeof(header),
        "HTTP/1.1 %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %lu\r\n"
        "Connection: close\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "\r\n",
        code_str,
        (unsigned long)(uint32_t)strlen(body));

    (void)http_send_all(client_fd, header, (uint32_t)hdr_len);
    (void)http_send_all(client_fd, body, (uint32_t)strlen(body));
}

/* ============================================================================
 * HTTP Request Parser
 * ============================================================================ */

static int http_get_content_length(const char *req)
{
    const char *p = strstr(req, "Content-Length:");
    if (p == NULL) {
        p = strstr(req, "content-length:");
    }
    if (p == NULL) {
        return 0;
    }
    p = strchr(p, ':');
    if (p == NULL) {
        return 0;
    }
    p++;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return atoi(p);
}

static bool http_parse_request(const char *req_buf, int len, http_request_t *req)
{
    if (req_buf == NULL || req == NULL || len <= 0) {
        return false;
    }

    memset(req, 0, sizeof(*req));

    const char *first_line_end = strstr(req_buf, "\r\n");
    if (first_line_end == NULL) return false;

    const char *space1 = strchr(req_buf, ' ');
    if (space1 == NULL) return false;
    uint32_t method_len = (uint32_t)(space1 - req_buf);
    if (method_len >= sizeof(req->method)) return false;
    memcpy(req->method, req_buf, method_len);
    req->method[method_len] = '\0';

    const char *space2 = strchr(space1 + 1, ' ');
    if (space2 == NULL) return false;
    uint32_t path_len = (uint32_t)(space2 - space1 - 1);
    if (path_len >= sizeof(req->path)) return false;
    memcpy(req->path, space1 + 1, path_len);
    req->path[path_len] = '\0';

    const char *body_start = strstr(first_line_end + 2, "\r\n\r\n");
    if (body_start != NULL) {
        body_start += 4;
        uint32_t body_len = (uint32_t)strlen(body_start);
        if (body_len >= sizeof(req->body)) {
            body_len = sizeof(req->body) - 1;
        }
        memcpy(req->body, body_start, body_len);
        req->body[body_len] = '\0';
        req->content_length = body_len;
    }

    return true;
}

/* ============================================================================
 * HTTP Route Handlers
 * ============================================================================ */

static uint32_t g_http_seq = 0;

/* GET / — send static HTML directly, no stack copy */
static void http_handle_get_root(int client_fd)
{
    const char *html = wifi_data_get_index_html();
    http_send_response(client_fd, "text/html; charset=utf-8", html);
}

static void http_handle_get_status(int client_fd)
{
    char buf[2048];
    wifi_data_build_status_json(buf, sizeof(buf), ++g_http_seq);
    http_send_response(client_fd, "application/json", buf);
}

static void http_handle_get_ping(int client_fd)
{
    http_send_response(client_fd, "application/json", "{\"ok\":true,\"msg\":\"pong\"}");
}

static void http_handle_post_trigger(int client_fd, const char *body)
{
    char rsp_buf[512];

    if (body == NULL || strlen(body) == 0) {
        wifi_data_build_response_json(rsp_buf, sizeof(rsp_buf), false, 0, NULL, "empty body");
        http_send_response(client_fd, "application/json", rsp_buf);
        return;
    }

    bool ok = wifi_command_process_json(body, rsp_buf, sizeof(rsp_buf));
    http_send_response(client_fd, "application/json", rsp_buf);
    (void)ok;
}

static void http_handle_post_light_off(int client_fd, const char *body)
{
    char rsp_buf[512];
    bool ok = wifi_command_process_off(body, rsp_buf, sizeof(rsp_buf));
    http_send_response(client_fd, "application/json", rsp_buf);
    (void)ok;
}

/* ============================================================================
 * Debug Route Handlers
 * ============================================================================ */

static void http_handle_get_debug_page(int client_fd)
{
    char html_buf[CONFIG_WIFI_HTTP_SEND_BUF_SIZE];
    web_debug_build_page_html(html_buf, sizeof(html_buf));
    http_send_response(client_fd, "text/html; charset=utf-8", html_buf);
}

static void http_handle_get_debug_json(int client_fd)
{
    static char buf[8192];
    web_debug_build_debug_json(buf, sizeof(buf));
    http_send_response(client_fd, "application/json", buf);
}

static void http_handle_get_i2c_scan(int client_fd)
{
    char buf[512];
    web_debug_build_i2c_scan_json(buf, sizeof(buf));
    http_send_response(client_fd, "application/json", buf);
}

static void http_handle_get_ina_raw(int client_fd)
{
    static char buf[2048];
    web_debug_build_ina_raw_json(buf, sizeof(buf));
    http_send_response(client_fd, "application/json", buf);
}

static void http_handle_get_bmi_debug(int client_fd)
{
    char buf[1024];
    web_debug_build_bmi_debug_json(buf, sizeof(buf));
    http_send_response(client_fd, "application/json", buf);
}

static void http_handle_get_sht40_debug(int client_fd)
{
    char buf[1024];
    web_debug_build_sht40_debug_json(buf, sizeof(buf));
    http_send_response(client_fd, "application/json", buf);
}

static void http_handle_get_faults(int client_fd)
{
    char buf[1024];
    web_debug_build_faults_json(buf, sizeof(buf));
    http_send_response(client_fd, "application/json", buf);
}

static void http_handle_post_selftest(int client_fd)
{
    char buf[1024];
    web_debug_run_selftest(buf, sizeof(buf));
    http_send_response(client_fd, "application/json", buf);
}

/* ============================================================================
 * Sequence Control Handlers (WiFi debug — uses same measure_sequence path)
 * ============================================================================ */

/* Manual JSON helpers for WiFi debug parsing (same pattern as control_command.c) */
static bool json_get_int_local(const char *json, const char *key, int *value)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *pos = strstr(json, search);
    if (pos == NULL) return false;
    pos = strchr(pos + strlen(search), ':');
    if (pos == NULL) return false;
    pos++;
    while (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r') pos++;
    *value = 0;
    bool negative = false;
    if (*pos == '-') { negative = true; pos++; }
    while (*pos >= '0' && *pos <= '9') { *value = *value * 10 + (*pos - '0'); pos++; }
    if (negative) *value = -*value;
    return true;
}

static void http_handle_post_sequence_start(int client_fd, const char *body)
{
    if (body == NULL || strlen(body) == 0) {
        http_send_error(client_fd, 400, "empty body");
        return;
    }

    ss928_sequence_cmd_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    snprintf(cmd.type, sizeof(cmd.type), "sequence_start");

    /* Generate a synthetic task_id for WiFi debug */
    snprintf(cmd.task_id, sizeof(cmd.task_id), "wifi_debug_%lu",
             (unsigned long)(uapi_tcxo_get_us() / 1000ULL));

    int val;
    if (json_get_int_local(body, "seconds", &val)) cmd.seconds = val;
    if (json_get_int_local(body, "duration", &val)) cmd.duration = val;
    if (json_get_int_local(body, "extraction_mode", &val)) cmd.extraction_mode = val;
    if (json_get_int_local(body, "led_period_ms", &val)) cmd.led_period_ms = (uint32_t)val;
    if (json_get_int_local(body, "led_on_ms", &val)) cmd.led_on_ms = (uint16_t)val;
    if (json_get_int_local(body, "led_start_delay_ms", &val)) cmd.led_start_delay_ms = (uint16_t)val;

    /* Default target to broadcast for WiFi debug */
    cmd.target_node_ids[0] = 0xFFFF;
    cmd.target_node_count = 1;

    /* Allow specifying target node */
    if (json_get_int_local(body, "target_node_id", &val) && val > 0 && val <= 65535) {
        cmd.target_node_ids[0] = (uint16_t)val;
    }

    bool ok = measure_sequence_start(&cmd);
    char rsp[512];
    snprintf(rsp, sizeof(rsp), "{\"ok\":%s,\"task_id\":\"%s\"}",
             ok ? "true" : "false", cmd.task_id);
    http_send_response(client_fd, "application/json", rsp);
}

static void http_handle_post_sequence_stop(int client_fd, const char *body)
{
    (void)body;
    const char *task_id = measure_sequence_get_task_id();
    if (task_id[0] == '\0') {
        http_send_error(client_fd, 400, "no active sequence");
        return;
    }
    bool ok = measure_sequence_stop(task_id, "wifi_debug_stop");
    char rsp[256];
    snprintf(rsp, sizeof(rsp), "{\"ok\":%s,\"task_id\":\"%s\"}",
             ok ? "true" : "false", task_id);
    http_send_response(client_fd, "application/json", rsp);
}

static void http_handle_get_status_full(int client_fd)
{
    static char buf[8192];
    const system_status_t *status = sensor_manager_get_status();
    const char *task_id = measure_sequence_get_task_id();
    bool running = measure_sequence_is_running();

    if (status == NULL) {
        snprintf(buf, sizeof(buf), "{\"ok\":false,\"error\":\"sensor not ready\"}");
        http_send_response(client_fd, "application/json", buf);
        return;
    }

    int pos = snprintf(buf, sizeof(buf),
        "{\"ok\":true,\"running\":%s,\"task_id\":\"%s\","
        "\"master\":{"
        "\"sle_state\":%u,\"wifi_state\":%u,"
        "\"fault_flags\":%lu,"
        "\"power\":{\"dc_v\":%.1f,\"dc_a\":%.2f},"
        "\"env\":{\"int_temp\":%.1f,\"int_rh\":%.1f,\"ext_temp\":%.1f,\"ext_rh\":%.1f},"
        "\"imu\":{\"acc\":[%d,%d,%d],\"gyro\":[%d,%d,%d],\"valid\":%s}"
        "},",
        running ? "true" : "false", task_id,
        status->sle_state, status->wifi_state,
        (unsigned long)status->fault_flags,
        (double)status->power.dc_bus_v, (double)status->power.dc_current_a,
        (double)status->env.internal_temp_c, (double)status->env.internal_rh,
        (double)status->env.external_temp_c, (double)status->env.external_rh,
        status->imu.acc_x_mg, status->imu.acc_y_mg, status->imu.acc_z_mg,
        status->imu.gyro_x_mdps, status->imu.gyro_y_mdps, status->imu.gyro_z_mdps,
        status->imu.valid ? "true" : "false");

    /* Remote nodes */
    pos += snprintf(buf + pos, sizeof(buf) - pos, "\"remote_nodes\":[");
    remote_node_info_t nodes[NODE_REGISTRY_MAX_NODES];
    uint8_t node_count = node_registry_snapshot(nodes, NODE_REGISTRY_MAX_NODES);
    for (uint8_t i = 0; i < node_count; i++) {
        if (i > 0) pos += snprintf(buf + pos, sizeof(buf) - pos, ",");
        const char *led_str = (nodes[i].led_state == 2) ? "blinking" :
                              (nodes[i].led_state == 1) ? "on" : "off";
        pos += snprintf(buf + pos, sizeof(buf) - pos,
            "{\"node_id\":\"node_%03u\",\"online\":%s,\"led\":\"%s\",\"rssi\":%d}",
            (unsigned int)nodes[i].node_id,
            nodes[i].online ? "true" : "false", led_str, (int)nodes[i].rssi);
    }
    if (pos < (int)sizeof(buf) - 4) {
        pos += snprintf(buf + pos, sizeof(buf) - pos, "]}");
    }

    http_send_response(client_fd, "application/json", buf);
}

/* ============================================================================
 * Client Handler
 * ============================================================================ */

static void wifi_http_handle_client(int client_fd)
{
    char req_buf[CONFIG_WIFI_HTTP_RECV_BUF_SIZE];
    int len;
    int total_len;
    int content_len;
    char *body_start;
    int header_len;
    int expected_total;

    memset(req_buf, 0, sizeof(req_buf));

    len = recv(client_fd, req_buf, sizeof(req_buf) - 1, 0);
    if (len <= 0) {
        return;
    }

    total_len = len;
    req_buf[total_len] = '\0';

    content_len = http_get_content_length(req_buf);
    body_start = strstr(req_buf, "\r\n\r\n");

    if (body_start != NULL && content_len > 0) {
        body_start += 4;
        header_len = (int)(body_start - req_buf);
        expected_total = header_len + content_len;

        while (total_len < expected_total &&
               total_len < (int)sizeof(req_buf) - 1) {
            int r = recv(client_fd,
                         req_buf + total_len,
                         sizeof(req_buf) - 1 - total_len,
                         0);
            if (r <= 0) {
                break;
            }
            total_len += r;
            req_buf[total_len] = '\0';
        }
    }

    http_request_t req;
    if (!http_parse_request(req_buf, total_len, &req)) {
        http_send_error(client_fd, 400, "bad request");
        return;
    }

    osal_printk("[HTTP] %s %s\r\n", req.method, req.path);

    if (strcmp(req.method, "OPTIONS") == 0) {
        http_send_options(client_fd);
        return;
    }

    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/") == 0) {
        http_handle_get_root(client_fd);
        return;
    }

    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/status") == 0) {
        http_handle_get_status(client_fd);
        return;
    }

    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/ping") == 0) {
        http_handle_get_ping(client_fd);
        return;
    }

    if (strcmp(req.method, "POST") == 0 && strcmp(req.path, "/api/trigger") == 0) {
        http_handle_post_trigger(client_fd, req.body);
        return;
    }

    if (strcmp(req.method, "POST") == 0 && strcmp(req.path, "/api/light/off") == 0) {
        http_handle_post_light_off(client_fd, req.body);
        return;
    }

    /* === Debug routes === */
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/debug") == 0) {
        http_handle_get_debug_page(client_fd);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/debug") == 0) {
        http_handle_get_debug_json(client_fd);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/i2c_scan") == 0) {
        http_handle_get_i2c_scan(client_fd);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/ina_raw") == 0) {
        http_handle_get_ina_raw(client_fd);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/bmi_debug") == 0) {
        http_handle_get_bmi_debug(client_fd);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/sht40_debug") == 0) {
        http_handle_get_sht40_debug(client_fd);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/faults") == 0) {
        http_handle_get_faults(client_fd);
        return;
    }
    if (strcmp(req.method, "POST") == 0 && strcmp(req.path, "/api/selftest") == 0) {
        http_handle_post_selftest(client_fd);
        return;
    }

    /* === Sequence control routes (WiFi debug — same code path as SS928 UART) === */
    if (strcmp(req.method, "POST") == 0 && strcmp(req.path, "/api/sequence/start") == 0) {
        http_handle_post_sequence_start(client_fd, req.body);
        return;
    }
    if (strcmp(req.method, "POST") == 0 && strcmp(req.path, "/api/sequence/stop") == 0) {
        http_handle_post_sequence_stop(client_fd, req.body);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/status/full") == 0) {
        http_handle_get_status_full(client_fd);
        return;
    }

    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/favicon.ico") == 0) {
        http_send_error(client_fd, 404, "no favicon");
        return;
    }

    http_send_error(client_fd, 404, "not found");
}

/* ============================================================================
 * HTTP Server Task
 * ============================================================================ */

void *wifi_http_server_task(const char *arg)
{
    unused(arg);

    int server_fd;
    int client_fd;
    struct sockaddr_in server_addr;
    struct sockaddr_in client_addr;
    socklen_t client_len;
    uint32_t opt = 1;

    osal_printk("[HTTP] Task started.\r\n");

    while (!wifi_is_ready()) {
        osal_msleep(500);
    }

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        osal_printk("[HTTP] socket failed.\r\n");
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        return NULL;
    }

    (void)setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(CONFIG_WIFI_HTTP_SERVER_PORT);
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        osal_printk("[HTTP] bind failed.\r\n");
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        lwip_close(server_fd);
        return NULL;
    }

    if (listen(server_fd, 4) < 0) {
        osal_printk("[HTTP] listen failed.\r\n");
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        lwip_close(server_fd);
        return NULL;
    }

    sensor_manager_clear_fault(FAULT_WIFI_SERVER_ERROR);

    osal_printk("[HTTP] Server started: http://%s:%d/\r\n",
                wifi_get_ap_ip_str(),
                CONFIG_WIFI_HTTP_SERVER_PORT);

    while (1) {
        client_len = sizeof(client_addr);
        client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            osal_msleep(20);
            continue;
        }

        wifi_http_handle_client(client_fd);
        lwip_close(client_fd);
    }

    return NULL;
}
