/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi data server task.
 *              Periodically sends sensor status data in JSON format.
 *
 * NOTE: The network I/O in wifi_data_server_task() uses placeholder APIs.
 *       Replace with actual SDK TCP/HTTP server APIs after consulting SDK sample.
 *       The JSON building functions are complete and ready to use.
 */

#include <stdio.h>
#include <string.h>
#include "soc_osal.h"
#include "common_def.h"
#include "wifi_data_server.h"
#include "wifi_main_controller.h"
#include "../drivers/sensor_manager.h"
#include "../sle/sle_packet.h"

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_WIFI_STATUS_PERIOD_MS
#define CONFIG_WIFI_STATUS_PERIOD_MS   1000
#endif

/* ============================================================================
 * HTML Page
 *
 * Static const to avoid stack overflow on large embedded systems.
 * ============================================================================ */

static const char g_index_html[] =
    "<!doctype html>\r\n"
    "<html>\r\n"
    "<head>\r\n"
    "<meta charset=\"utf-8\">\r\n"
    "<title>Total Control</title>\r\n"
    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\r\n"
    "<style>\r\n"
    "body{font-family:Arial,sans-serif;margin:16px;background:#f6f7fb;}\r\n"
    ".card{background:#fff;border-radius:10px;padding:12px;margin:10px 0;box-shadow:0 1px 5px #ccc;}\r\n"
    ".row{display:flex;justify-content:space-between;margin:4px 0;}\r\n"
    "input,select,button{padding:8px;margin:4px 0;width:100%;box-sizing:border-box;}\r\n"
    "button{background:#1677ff;color:white;border:0;border-radius:6px;}\r\n"
    "button.off{background:#d9363e;}\r\n"
    "pre{white-space:pre-wrap;}\r\n"
    "</style>\r\n"
    "</head>\r\n"
    "<body>\r\n"
    "<h2>Total Control</h2>\r\n"
    "<p><a href=\"/debug\">Debug Page</a></p>\r\n"
    "<div class=\"card\"><h3>Status</h3><div id=\"st\">Loading...</div></div>\r\n"
    "<div class=\"card\">\r\n"
    "<h3>IR Light Control</h3>\r\n"
    "<label>Target Node ID</label><input id=\"tid\" type=\"number\" value=\"1\">\r\n"
    "<label>Mode</label><select id=\"md\"><option value=\"off\">off</option><option value=\"on\">on</option><option value=\"blink\" selected>blink</option><option value=\"burst\">burst</option></select>\r\n"
    "<label>Freq Hz</label><input id=\"fh\" type=\"number\" value=\"10\">\r\n"
    "<label>On Time ms</label><input id=\"ot\" type=\"number\" value=\"30\">\r\n"
    "<label>Duration ms</label><input id=\"dr\" type=\"number\" value=\"5000\">\r\n"
    "<label>Start Delay ms</label><input id=\"sd\" type=\"number\" value=\"0\">\r\n"
    "<label>Repeat Count</label><input id=\"rc\" type=\"number\" value=\"0\">\r\n"
    "<label>Duty %</label><input id=\"dp\" type=\"number\" value=\"50\">\r\n"
    "<button onclick=\"sendTrigger()\">Send Trigger</button>\r\n"
    "<button class=\"off\" onclick=\"sendOff()\">Light OFF</button>\r\n"
    "</div>\r\n"
    "<div class=\"card\"><h3>Response</h3><pre id=\"rs\"></pre></div>\r\n"
    "<script>\r\n"
    "async function refreshStatus(){\r\n"
    "try{\r\n"
    "const r=await fetch('/api/status');\r\n"
    "const d=await r.json();\r\n"
    "document.getElementById('st').innerHTML=\r\n"
    "'<div class=\"row\"><b>Uptime</b><span>'+(d.uptime_ms/1000).toFixed(0)+'s</span></div>'+"
    "'<div class=\"row\"><b>Int Temp</b><span>'+d.internal.temp_c+' C</span></div>'+"
    "'<div class=\"row\"><b>Int RH</b><span>'+d.internal.rh+' %</span></div>'+"
    "'<div class=\"row\"><b>Ext Temp</b><span>'+d.external.temp_c+' C</span></div>'+"
    "'<div class=\"row\"><b>Ext RH</b><span>'+d.external.rh+' %</span></div>'+"
    "'<div class=\"row\"><b>DC</b><span>'+d.power.dc_v+' V/'+d.power.dc_a+' A</span></div>'+"
    "'<div class=\"row\"><b>UPS</b><span>'+d.power.ups_v+' V/'+d.power.ups_a+' A</span></div>'+"
    "'<div class=\"row\"><b>3V3</b><span>'+d.power.sys3v3_v+' V/'+d.power.sys3v3_a+' A</span></div>'+"
    "'<div class=\"row\"><b>BMI valid</b><span>'+d.bmi.valid+'</span></div>'+"
    "'<div class=\"row\"><b>Acc</b><span>'+d.bmi.acc_x_mg+','+d.bmi.acc_y_mg+','+d.bmi.acc_z_mg+' mg</span></div>'+"
    "'<div class=\"row\"><b>Gyro</b><span>'+d.bmi.gyro_x_mdps+','+d.bmi.gyro_y_mdps+','+d.bmi.gyro_z_mdps+' mdps</span></div>'+"
    "'<div class=\"row\"><b>SLE</b><span>'+d.sle_state+'</span></div>'+"
    "'<div class=\"row\"><b>WiFi</b><span>'+d.wifi_state+'</span></div>'+"
    "'<div class=\"row\"><b>Remote</b><span>state='+d.remote.light_state+' cmd='+d.remote.last_cmd_seq+' ack='+d.remote.last_ack_seq+'</span></div>'+"
    "'<div class=\"row\"><b>Faults</b><span>0x'+d.fault_flags.toString(16)+'</span></div>';\r\n"
    "}catch(e){document.getElementById('st').innerText='Connect failed: '+e;}\r\n"
    "}\r\n"
    "async function sendTrigger(){\r\n"
    "const body={target_node_id:Number(document.getElementById('tid').value),mode:document.getElementById('md').value,freq_hz:Number(document.getElementById('fh').value),on_time_ms:Number(document.getElementById('ot').value),duration_ms:Number(document.getElementById('dr').value),start_delay_ms:Number(document.getElementById('sd').value),repeat_count:Number(document.getElementById('rc').value),duty_percent:Number(document.getElementById('dp').value)};\r\n"
    "const r=await fetch('/api/trigger',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});\r\n"
    "document.getElementById('rs').innerText=await r.text();\r\n"
    "refreshStatus();\r\n"
    "}\r\n"
    "async function sendOff(){\r\n"
    "const body={target_node_id:Number(document.getElementById('tid').value),mode:'off'};\r\n"
    "const r=await fetch('/api/light/off',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});\r\n"
    "document.getElementById('rs').innerText=await r.text();\r\n"
    "refreshStatus();\r\n"
    "}\r\n"
    "setInterval(refreshStatus,1000);\r\n"
    "refreshStatus();\r\n"
    "</script>\r\n"
    "</body>\r\n"
    "</html>\r\n";

const char *wifi_data_get_index_html(void)
{
    return g_index_html;
}

uint32_t wifi_data_get_index_html_len(void)
{
    return (uint32_t)(sizeof(g_index_html) - 1);
}

uint32_t wifi_data_build_index_html(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) {
        return 0;
    }

    uint32_t html_len = (uint32_t)(sizeof(g_index_html) - 1);

    if (buf_len <= html_len) {
        osal_printk("[WIFI_DATA] HTML buffer too small: need=%lu have=%lu\r\n",
                    (unsigned long)(html_len + 1),
                    (unsigned long)buf_len);
        memcpy(buf, g_index_html, buf_len - 1);
        buf[buf_len - 1] = '\0';
        return buf_len - 1;
    }

    memcpy(buf, g_index_html, html_len);
    buf[html_len] = '\0';
    return html_len;
}

/* ============================================================================
 * Fixed-Point Format Helpers (avoid non-standard %%f in embedded printf)
 * ============================================================================ */

static void format_fixed_2(char *buf, uint32_t len, int32_t value_x100)
{
    bool neg = false;
    if (value_x100 < 0) {
        neg = true;
        value_x100 = -value_x100;
    }

    int32_t i = value_x100 / 100;
    int32_t f = value_x100 % 100;

    if (neg) {
        snprintf(buf, len, "-%ld.%02ld", (long)i, (long)f);
    } else {
        snprintf(buf, len, "%ld.%02ld", (long)i, (long)f);
    }
}

static void format_fixed_3(char *buf, uint32_t len, int32_t value_x1000)
{
    bool neg = false;
    if (value_x1000 < 0) {
        neg = true;
        value_x1000 = -value_x1000;
    }

    int32_t i = value_x1000 / 1000;
    int32_t f = value_x1000 % 1000;

    if (neg) {
        snprintf(buf, len, "-%ld.%03ld", (long)i, (long)f);
    } else {
        snprintf(buf, len, "%ld.%03ld", (long)i, (long)f);
    }
}

/* ============================================================================
 * JSON Builders
 * ============================================================================ */

uint32_t wifi_data_build_status_json(char *buf, uint32_t buf_len, uint32_t seq)
{
    const system_status_t *status = sensor_manager_get_status();
    if (status == NULL || buf == NULL) {
        return 0;
    }

    /* Format floating point values manually to avoid printf %f on limited embedded libc */
    int32_t int_temp_int = (int32_t)(status->env.internal_temp_c * 100.0f);
    int32_t int_rh_int = (int32_t)(status->env.internal_rh * 100.0f);
    int32_t int_temp_ext = (int32_t)(status->env.external_temp_c * 100.0f);
    int32_t int_rh_ext = (int32_t)(status->env.external_rh * 100.0f);

    int32_t dc_v_x100 = (int32_t)(status->power.dc_bus_v * 100.0f);
    int32_t dc_a_x1000 = (int32_t)(status->power.dc_current_a * 1000.0f);
    int32_t ups_v_x100 = (int32_t)(status->power.ups_bus_v * 100.0f);
    int32_t ups_a_x1000 = (int32_t)(status->power.ups_current_a * 1000.0f);
    int32_t sys3v3_v_x100 = (int32_t)(status->power.sys3v3_v * 100.0f);
    int32_t sys3v3_a_x1000 = (int32_t)(status->power.sys3v3_current_a * 1000.0f);

    char dc_v_str[16], dc_a_str[16];
    char ups_v_str[16], ups_a_str[16];
    char sys_v_str[16], sys_a_str[16];
    char t_int_str[16], rh_int_str[16];
    char t_ext_str[16], rh_ext_str[16];

    format_fixed_2(dc_v_str, sizeof(dc_v_str), dc_v_x100);
    format_fixed_3(dc_a_str, sizeof(dc_a_str), dc_a_x1000);
    format_fixed_2(ups_v_str, sizeof(ups_v_str), ups_v_x100);
    format_fixed_3(ups_a_str, sizeof(ups_a_str), ups_a_x1000);
    format_fixed_2(sys_v_str, sizeof(sys_v_str), sys3v3_v_x100);
    format_fixed_3(sys_a_str, sizeof(sys_a_str), sys3v3_a_x1000);
    format_fixed_2(t_int_str, sizeof(t_int_str), int_temp_int);
    format_fixed_2(rh_int_str, sizeof(rh_int_str), int_rh_int);
    format_fixed_2(t_ext_str, sizeof(t_ext_str), int_temp_ext);
    format_fixed_2(rh_ext_str, sizeof(rh_ext_str), int_rh_ext);

    return (uint32_t)snprintf(buf, buf_len,
        "{"
        "\"seq\":%lu,"
        "\"uptime_ms\":%lu,"
        "\"internal\":{"
            "\"temp_c\":%s,"
            "\"rh\":%s"
        "},"
        "\"external\":{"
            "\"temp_c\":%s,"
            "\"rh\":%s"
        "},"
        "\"power\":{"
            "\"dc_v\":%s,"
            "\"dc_a\":%s,"
            "\"ups_v\":%s,"
            "\"ups_a\":%s,"
            "\"sys3v3_v\":%s,"
            "\"sys3v3_a\":%s"
        "},"
        "\"bmi\":{"
            "\"valid\":%s,"
            "\"acc_x_mg\":%d,"
            "\"acc_y_mg\":%d,"
            "\"acc_z_mg\":%d,"
            "\"gyro_x_mdps\":%d,"
            "\"gyro_y_mdps\":%d,"
            "\"gyro_z_mdps\":%d"
        "},"
        "\"wifi_state\":%u,"
        "\"sle_state\":%u,"
        "\"remote\":{"
            "\"light_state\":%u,"
            "\"last_cmd_seq\":%lu,"
            "\"last_ack_seq\":%lu"
        "},"
        "\"fault_flags\":%lu"
        "}",
        (unsigned long)seq,
        (unsigned long)status->uptime_ms,
        t_int_str, rh_int_str,
        t_ext_str, rh_ext_str,
        dc_v_str, dc_a_str,
        ups_v_str, ups_a_str,
        sys_v_str, sys_a_str,
        status->imu.valid ? "true" : "false",
        status->imu.acc_x_mg,
        status->imu.acc_y_mg,
        status->imu.acc_z_mg,
        status->imu.gyro_x_mdps,
        status->imu.gyro_y_mdps,
        status->imu.gyro_z_mdps,
        (unsigned int)status->wifi_state,
        (unsigned int)status->sle_state,
        (unsigned int)status->remote_light_state,
        (unsigned long)status->last_cmd_seq,
        (unsigned long)status->remote_last_ack_seq,
        (unsigned long)status->fault_flags);
}

uint32_t wifi_data_build_response_json(char *buf, uint32_t buf_len,
                                       bool ok, uint32_t cmd_seq,
                                       const char *message, const char *error)
{
    if (ok) {
        return (uint32_t)snprintf(buf, buf_len,
            "{\"ok\":true,\"cmd_seq\":%lu,\"message\":\"%s\"}",
            (unsigned long)cmd_seq,
            message ? message : "sent by SLE");
    } else {
        return (uint32_t)snprintf(buf, buf_len,
            "{\"ok\":false,\"error\":\"%s\"}",
            error ? error : "unknown error");
    }
}

/*
 * Deprecated:
 * Do not create this task. Unified wifi_http_server_task in
 * wifi/wifi_http_server.c handles all HTTP routes.
 * wifi_data_server.c is retained only as HTML/JSON builder library.
 */
void *wifi_data_server_task(const char *arg)
{
    unused(arg);
    osal_printk("[WIFI_DATA] Deprecated task - use WifiHttpTask instead.\r\n");
    while (1) {
        osal_msleep(60000);
    }
    return NULL;
}
