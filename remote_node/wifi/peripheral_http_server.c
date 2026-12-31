/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Local SoftAP HTTP diagnostics server for StarBridge WS63 remote node.
 *              Uses fixed-point formatting and json_lite helpers.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "soc_osal.h"
#include "common_def.h"
#include "gpio.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "peripheral_wifi.h"
#include "peripheral_http_server.h"
#include "../led/led_controller.h"
#include "sensor_manager.h"
#include "board_bmh63_pins.h"
#include "json_lite.h"

#ifndef CONFIG_PERIPHERAL_WIFI_HTTP_PORT
#define CONFIG_PERIPHERAL_WIFI_HTTP_PORT 80
#endif

#define HTTP_RECV_SIZE 1024

static uint32_t g_web_cmd_seq = 0x80000000U;

static const char g_index_html[] =
"<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>被控端红外灯调试</title><style>"
"body{font-family:Arial,sans-serif;background:#101827;color:#e5e7eb;margin:0;padding:20px}"
".box{max-width:760px;margin:auto;background:#1f2937;padding:20px;border-radius:14px}"
"h1{font-size:24px}.state{font-size:30px;font-weight:bold;margin:15px 0}"
"button{border:0;border-radius:9px;padding:13px 20px;margin:5px;font-size:16px;color:white;cursor:pointer}"
".on{background:#dc2626}.off{background:#374151}.blink{background:#2563eb}"
"input{width:95px;padding:9px;margin:4px;border-radius:7px;border:1px solid #64748b}"
"pre{white-space:pre-wrap;background:#111827;padding:12px;border-radius:8px}"
"</style></head><body><div class='box'><h1>被控端 Wi-Fi Web 调试</h1>"
"<div>红外灯状态</div><div id='state' class='state'>读取中...</div>"
"<button class='on' onclick=cmd('/api/led/on')>常亮</button>"
"<button class='off' onclick=cmd('/api/led/off')>关闭</button><hr>"
"<div>周期(ms) <input id='period' type='number' value='1000' min='20'></div>"
"<div>亮灯(ms) <input id='ontime' type='number' value='500' min='10'></div>"
"<div>持续(ms) <input id='duration' type='number' value='5000' min='100'></div>"
"<button class='blink' onclick=blink()>开始闪烁</button>"
"<h3>设备状态</h3><pre id='info'></pre></div><script>"
"async function cmd(p,b){let r=await fetch(p,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b||{})});let j=await r.json();if(!j.ok)alert(j.error||'失败');await status()}"
"function blink(){cmd('/api/led/blink',{period_ms:+period.value,on_time_ms:+ontime.value,duration_ms:+duration.value})}"
"async function status(){try{let j=await (await fetch('/api/status')).json();state.textContent=j.led_state;state.style.color=j.led_state==='ON'?'#ef4444':j.led_state==='BLINKING'?'#60a5fa':'#9ca3af';info.textContent=JSON.stringify(j,null,2)}catch(e){state.textContent='离线'}}"
"setInterval(status,1000);status()</script></body></html>";

static bool send_all(int fd, const char *data, uint32_t len)
{
    uint32_t sent = 0;
    while (sent < len) {
        int ret = send(fd, data + sent, len - sent, 0);
        if (ret <= 0) return false;
        sent += (uint32_t)ret;
    }
    return true;
}

static void send_response(int fd, const char *type, const char *body)
{
    char header[256];
    uint32_t len = (body == NULL) ? 0 : (uint32_t)strlen(body);
    int n = snprintf(header, sizeof(header),
        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lu\r\n"
        "Connection: close\r\n\r\n",
        type, (unsigned long)len);
    (void)send_all(fd, header, (uint32_t)n);
    if (len > 0) (void)send_all(fd, body, len);
}

static void send_error(int fd, const char *error)
{
    char body[160];
    snprintf(body, sizeof(body), "{\"ok\":false,\"error\":\"%s\"}", error ? error : "error");
    send_response(fd, "application/json", body);
}

static const char *led_state_name(uint8_t state)
{
    if (state == LED_STATE_ON) return "ON";
    if (state == LED_STATE_BLINKING) return "BLINKING";
    return "OFF";
}

static void handle_status(int fd)
{
    char body[1024];
    system_status_t s;
    if (!sensor_manager_get_status_snapshot(&s)) {
        send_error(fd, "status unavailable");
        return;
    }

    uint8_t stat1 = (uapi_gpio_get_val(PIN_CHG_STAT1) == GPIO_LEVEL_HIGH) ? 1 : 0;
    uint8_t stat2 = (uapi_gpio_get_val(PIN_CHG_STAT2) == GPIO_LEVEL_HIGH) ? 1 : 0;
    const char *charger_state = (stat1 == 0 && stat2 == 1) ? "charging" :
                                (stat1 == 1 && stat2 == 0) ? "full" :
                                (stat1 == 1 && stat2 == 1) ? "standby" : "fault";

    char sol_v[16], sol_a[16], bat_v[16], sys_a[16], v33_v[16], v33_a[16], tc[16], rh[16];
    json_lite_format_fixed_3(sol_v, sizeof(sol_v), (int32_t)(s.power.dc_bus_v * 1000.0f));
    json_lite_format_fixed_3(sol_a, sizeof(sol_a), (int32_t)(s.power.dc_current_a * 1000.0f));
    json_lite_format_fixed_3(bat_v, sizeof(bat_v), (int32_t)(s.power.ups_bus_v * 1000.0f));
    json_lite_format_fixed_3(sys_a, sizeof(sys_a), (int32_t)(s.power.ups_current_a * 1000.0f));
    json_lite_format_fixed_3(v33_v, sizeof(v33_v), (int32_t)(s.power.sys3v3_v * 1000.0f));
    json_lite_format_fixed_3(v33_a, sizeof(v33_a), (int32_t)(s.power.sys3v3_current_a * 1000.0f));
    json_lite_format_fixed_2(tc, sizeof(tc), (int32_t)(s.env.internal_temp_c * 100.0f));
    json_lite_format_fixed_2(rh, sizeof(rh), (int32_t)(s.env.internal_rh * 100.0f));

    snprintf(body, sizeof(body),
        "{\"ok\":true,\"led_state\":\"%s\",\"last_cmd_seq\":%lu,"
        "\"sle_state\":%u,\"wifi_state\":%u,\"fault_flags\":%lu,"
        "\"power\":{\"solar_bus_v\":%s,\"solar_current_a\":%s,"
        "\"battery_bus_v\":%s,\"system_current_a\":%s,"
        "\"v3v3_bus_v\":%s,\"v3v3_current_a\":%s},"
        "\"environment\":{\"temperature_c\":%s,\"humidity_rh\":%s},"
        "\"imu\":{\"valid\":%s,\"acc_x_mg\":%d,\"acc_y_mg\":%d,\"acc_z_mg\":%d,"
        "\"gyro_x_mdps\":%d,\"gyro_y_mdps\":%d,\"gyro_z_mdps\":%d},"
        "\"charger\":{\"stat1\":%u,\"stat2\":%u,\"state\":\"%s\"}}",
        led_state_name(led_controller_get_state()),
        (unsigned long)led_controller_get_last_cmd_seq(),
        s.sle_state, s.wifi_state, (unsigned long)s.fault_flags,
        sol_v, sol_a, bat_v, sys_a, v33_v, v33_a, tc, rh,
        s.imu.valid ? "true" : "false",
        s.imu.acc_x_mg, s.imu.acc_y_mg, s.imu.acc_z_mg,
        s.imu.gyro_x_mdps, s.imu.gyro_y_mdps, s.imu.gyro_z_mdps,
        stat1, stat2, charger_state);
    send_response(fd, "application/json", body);
}

static int get_content_length(const char *request)
{
    const char *p = strstr(request, "Content-Length:");
    if (p == NULL) p = strstr(request, "content-length:");
    if (p == NULL || (p = strchr(p, ':')) == NULL) return 0;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    return atoi(p);
}

static void handle_blink(int fd, const char *body)
{
    uint32_t period_ms = 1000;
    uint32_t on_time_ms = 500;
    uint32_t duration_ms = 5000;
    char rsp[160];

    (void)json_lite_get_uint32(body, "period_ms", &period_ms);
    (void)json_lite_get_uint32(body, "on_time_ms", &on_time_ms);
    (void)json_lite_get_uint32(body, "duration_ms", &duration_ms);

    if (period_ms < 20 || period_ms > 60000 || on_time_ms < 10 ||
        on_time_ms >= period_ms || duration_ms < 100 || duration_ms > 3600000) {
        send_error(fd, "invalid blink parameters");
        return;
    }

    g_web_cmd_seq++;
    bool ok = led_controller_start_sequence(g_web_cmd_seq, 0x57454255U,
        period_ms, (uint16_t)on_time_ms, duration_ms, 0);
    snprintf(rsp, sizeof(rsp), "{\"ok\":%s,\"cmd_seq\":%lu,\"led_state\":\"%s\"}",
        ok ? "true" : "false", (unsigned long)g_web_cmd_seq,
        led_state_name(led_controller_get_state()));
    send_response(fd, "application/json", rsp);
}

static void handle_client(int fd)
{
    char req[HTTP_RECV_SIZE];
    char method[8] = { 0 };
    char path[96] = { 0 };
    const char *body;
    char *header_end;
    int total_len = recv(fd, req, sizeof(req) - 1, 0);
    if (total_len <= 0) return;

    req[total_len] = '\0';
    int content_len = get_content_length(req);
    header_end = strstr(req, "\r\n\r\n");
    if (header_end != NULL && content_len > 0) {
        int expected_len = (int)(header_end + 4 - req) + content_len;
        while (total_len < expected_len && total_len < (int)sizeof(req) - 1) {
            int received = recv(fd, req + total_len, sizeof(req) - 1 - total_len, 0);
            if (received <= 0) break;
            total_len += received;
            req[total_len] = '\0';
        }
    }
    if (sscanf(req, "%7s %95s", method, path) != 2) {
        send_error(fd, "bad request");
        return;
    }
    body = (header_end == NULL) ? "" : (header_end + 4);
    osal_printk("[PERIPH_HTTP] %s %s\r\n", method, path);

    if (strcmp(method, "OPTIONS") == 0) {
        send_response(fd, "text/plain", "");
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/") == 0) {
        send_response(fd, "text/html; charset=utf-8", g_index_html);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/status") == 0) {
        handle_status(fd);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/ping") == 0) {
        send_response(fd, "application/json", "{\"ok\":true,\"msg\":\"pong\"}");
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/led/on") == 0) {
        led_controller_set_manual(true);
        send_response(fd, "application/json", "{\"ok\":true,\"led_state\":\"ON\"}");
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/led/off") == 0) {
        led_controller_set_manual(false);
        send_response(fd, "application/json", "{\"ok\":true,\"led_state\":\"OFF\"}");
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/led/blink") == 0) {
        handle_blink(fd, body);
    } else {
        send_error(fd, "not found");
    }
}

void *peripheral_http_server_task(const char *arg)
{
    int server_fd;
    struct sockaddr_in addr;
    uint32_t reuse = 1;
    unused(arg);

    while (!peripheral_wifi_is_ready()) {
        osal_msleep(200);
    }
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) return NULL;
    (void)setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(CONFIG_PERIPHERAL_WIFI_HTTP_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(server_fd, 4) < 0) {
        osal_printk("[PERIPH_HTTP] bind/listen failed.\r\n");
        lwip_close(server_fd);
        return NULL;
    }
    osal_printk("[PERIPH_HTTP] Web ready: http://%s:%d/\r\n",
                peripheral_wifi_get_ip(), CONFIG_PERIPHERAL_WIFI_HTTP_PORT);
    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) {
            osal_msleep(20);
            continue;
        }
        handle_client(client_fd);
        lwip_close(client_fd);
    }
    return NULL;
}
