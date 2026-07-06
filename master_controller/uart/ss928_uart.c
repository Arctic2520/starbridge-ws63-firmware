/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SS928 UART2 communication implementation.
 *              JSON Line RX/TX over UART2 at the configured baud rate, 8N1.
 */

#include <string.h>
#include <stdio.h>
#include "soc_osal.h"
#include "osal_mutex.h"
#include "uart.h"
#include "errcode.h"
#include "../board_bmh63_pins.h"
#include "ss928_uart.h"
#include "../protocol/ss928_protocol.h"
#include "../sle/node_registry.h"
#include "../drivers/sensor_manager.h"
#include "../control/measure_sequence.h"

#if defined(CONFIG_DEBUG_UART) && (CONFIG_DEBUG_UART == UART_BUS_SS928)
#error "CONFIG_DEBUG_UART conflicts with SS928 UART2 link"
#endif
#if defined(CONFIG_LOG_UART) && (CONFIG_LOG_UART == UART_BUS_SS928)
#error "CONFIG_LOG_UART conflicts with SS928 UART2 link"
#endif
#if defined(CONFIG_AT_UART) && (CONFIG_AT_UART == UART_BUS_SS928)
#error "CONFIG_AT_UART conflicts with SS928 UART2 link"
#endif
#if defined(CONFIG_WVT_UART) && (CONFIG_WVT_UART == UART_BUS_SS928)
#error "CONFIG_WVT_UART conflicts with SS928 UART2 link"
#endif
#if defined(CONFIG_TESTSUIT_UART) && (CONFIG_TESTSUIT_UART == UART_BUS_SS928)
#error "CONFIG_TESTSUIT_UART conflicts with SS928 UART2 link"
#endif

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_SS928_UART_BAUDRATE
#define CONFIG_SS928_UART_BAUDRATE      115200
#endif
#ifndef CONFIG_SS928_STATUS_REPORT_PERIOD_MS
#define CONFIG_SS928_STATUS_REPORT_PERIOD_MS 5000
#endif
#ifndef CONFIG_SS928_UART_LINE_MAX
#define CONFIG_SS928_UART_LINE_MAX      1024
#endif
#ifndef CONFIG_SS928_UART_RX_BUFFER_SIZE
#define CONFIG_SS928_UART_RX_BUFFER_SIZE 1024
#endif

/* ============================================================================
 * Static State
 * ============================================================================ */
static bool g_initialized = false;
static uint32_t g_uart_seq = 1;
static uint8_t g_uart_rx_buff[CONFIG_SS928_UART_RX_BUFFER_SIZE];
static osal_mutex g_uart_tx_mutex;

/* ============================================================================
 * UART2 Byte Read / Write
 *
 * Using WS63 SDK UART API with polling read (timeout=0, non-blocking).
 * ============================================================================ */

static int32_t uart2_read_bytes(uint8_t *data, uint32_t len)
{
    if (data == NULL || len == 0) return 0;
    return uapi_uart_read(UART_BUS_SS928, data, len, 0);
}

static bool uart2_write_bytes(const uint8_t *data, uint32_t len)
{
    if (data == NULL || len == 0) return false;
    int32_t ret = uapi_uart_write(UART_BUS_SS928, data, len, 0);
    return (ret == (int32_t)len);
}

/* ============================================================================
 * Public API
 * ============================================================================ */

bool ss928_uart_init(void)
{
    errcode_t ret;

    if (osal_mutex_init(&g_uart_tx_mutex) != OSAL_SUCCESS) {
        osal_printk("[SS928_UART] TX mutex init failed.\r\n");
        return false;
    }

    /* Configure pinmux for UART2 (TX=GPIO08, RX=GPIO07) */
    board_ss928_uart2_pinmux();

    uart_attr_t attr = {
        .baud_rate = CONFIG_SS928_UART_BAUDRATE,
        .data_bits = UART_DATA_BIT_8,
        .stop_bits = UART_STOP_BIT_1,
        .parity = UART_PARITY_NONE,
    };

    uart_pin_config_t pin_config = {
        .tx_pin = PIN_SS928_UART_TX,
        .rx_pin = PIN_SS928_UART_RX,
        .cts_pin = PIN_NONE,
        .rts_pin = PIN_NONE,
    };

    uart_buffer_config_t buffer_config = {
        .rx_buffer = g_uart_rx_buff,
        .rx_buffer_size = sizeof(g_uart_rx_buff),
    };

    ret = uapi_uart_init(UART_BUS_SS928, &pin_config, &attr, NULL, &buffer_config);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SS928_UART] Init failed, ret=%d\r\n", (int)ret);
        return false;
    }

    g_initialized = true;
    g_uart_seq = 1;
    osal_printk("[SS928_UART] Initialized UART2 at %lu baud, 8N1 (TX=GPIO08 RX=GPIO07).\r\n",
                (unsigned long)CONFIG_SS928_UART_BAUDRATE);
    ss928_uart_send_line("{\"type\":\"uart_boot\",\"src\":\"ws63_master\",\"dst\":\"ss928\",\"baud\":115200}");
    return true;
}

bool ss928_uart_send_line(const char *json_line)
{
    if (!g_initialized) {
        osal_printk("[SS928_UART] Not initialized, cannot send.\r\n");
        return false;
    }
    if (json_line == NULL || json_line[0] == '\0') {
        return false;
    }

    if (osal_mutex_lock(&g_uart_tx_mutex) != OSAL_SUCCESS) {
        osal_printk("[SS928_UART] TX mutex lock failed.\r\n");
        return false;
    }

    bool ok = true;
    uint32_t len = (uint32_t)strlen(json_line);
    if (!uart2_write_bytes((const uint8_t *)json_line, len)) {
        osal_printk("[SS928_UART] TX failed.\r\n");
        ok = false;
    }

    /* Append newline */
    uint8_t nl = '\n';
    if (ok && !uart2_write_bytes(&nl, 1)) {
        osal_printk("[SS928_UART] TX newline failed.\r\n");
        ok = false;
    }

    osal_mutex_unlock(&g_uart_tx_mutex);
    return ok;
}

bool ss928_uart_send_ack(const char *task_id, uint32_t ack_for_seq,
                         const char *ack_for, const char *status)
{
    char line[512];
    uint32_t seq = g_uart_seq++;

    snprintf(line, sizeof(line),
        "{\"type\":\"ack\",\"seq\":%lu,\"task_id\":\"%s\","
        "\"src\":\"ws63_master\",\"dst\":\"ss928\",\"timestamp\":0,"
        "\"data\":{\"ack_for\":\"%s\",\"ack_for_seq\":%lu,\"status\":\"%s\"}}",
        (unsigned long)seq,
        task_id ? task_id : "",
        ack_for ? ack_for : "unknown",
        (unsigned long)ack_for_seq,
        status ? status : "unknown");

    return ss928_uart_send_line(line);
}

bool ss928_uart_send_error(const char *task_id, const char *error_code,
                           const char *message)
{
    char line[512];
    uint32_t seq = g_uart_seq++;

    snprintf(line, sizeof(line),
        "{\"type\":\"error\",\"seq\":%lu,\"task_id\":\"%s\","
        "\"src\":\"ws63_master\",\"dst\":\"ss928\",\"timestamp\":0,"
        "\"data\":{\"error_code\":\"%s\",\"error_msg\":\"%s\",\"recoverable\":true}}",
        (unsigned long)seq,
        task_id ? task_id : "",
        error_code ? error_code : "unknown",
        message ? message : "");

    return ss928_uart_send_line(line);
}

bool ss928_uart_send_sequence_event(const char *task_id, const char *event,
                                    uint16_t node_id, uint32_t cmd_seq,
                                    bool ack, uint8_t led_state)
{
    char line[512];
    uint32_t seq = g_uart_seq++;
    const char *led_str = (led_state == 2) ? "blinking" :
                          (led_state == 1) ? "on" : "off";

    snprintf(line, sizeof(line),
        "{\"type\":\"sequence_event\",\"seq\":%lu,\"task_id\":\"%s\","
        "\"src\":\"ws63_master\",\"dst\":\"ss928\",\"timestamp\":0,"
        "\"data\":{\"event\":\"%s\",\"node_id\":\"node_%03u\","
        "\"cmd_seq\":%lu,\"ack\":%s,\"led_state\":\"%s\"}}",
        (unsigned long)seq,
        task_id ? task_id : "",
        event ? event : "unknown",
        (unsigned int)node_id,
        (unsigned long)cmd_seq,
        ack ? "true" : "false",
        led_str);

    return ss928_uart_send_line(line);
}

bool ss928_uart_send_status_report(void)
{
    char line[4096];
    uint32_t seq = g_uart_seq++;
    const system_status_t *status = sensor_manager_get_status();
    const char *task_id = measure_sequence_get_task_id();

    if (status == NULL) {
        /* Send minimal status if sensor manager not ready */
        snprintf(line, sizeof(line),
            "{\"type\":\"status_report\",\"seq\":%lu,\"task_id\":\"%s\","
            "\"src\":\"ws63_master\",\"dst\":\"ss928\",\"timestamp\":0,"
            "\"data\":{\"master\":{\"device_id\":\"ws63_master001\","
            "\"sle_state\":\"init\",\"wifi_debug\":\"init\","
            "\"fault_flags\":0},\"remote_nodes\":[]}}",
            (unsigned long)seq, task_id);
        return ss928_uart_send_line(line);
    }

    /* Build master section */
    const char *sle_str = (status->sle_state == SLE_STATE_CONNECTED) ? "connected" :
                          (status->sle_state == SLE_STATE_ADVERTISING) ? "advertising" :
                          (status->sle_state == SLE_STATE_ERROR) ? "error" : "off";
    const char *wifi_str = (status->wifi_state == WIFI_STATE_AP_ACTIVE) ? "ap_active" :
                           (status->wifi_state == WIFI_STATE_ERROR) ? "error" : "off";

    /* Start JSON */
    int pos = snprintf(line, sizeof(line),
        "{\"type\":\"status_report\",\"seq\":%lu,\"task_id\":\"%s\","
        "\"src\":\"ws63_master\",\"dst\":\"ss928\",\"timestamp\":0,"
        "\"data\":{\"master\":{"
        "\"device_id\":\"ws63_master001\","
        "\"sle_state\":\"%s\",\"wifi_debug\":\"%s\","
        "\"fault_flags\":%lu,",
        (unsigned long)seq, task_id, sle_str, wifi_str,
        (unsigned long)status->fault_flags);

    /* Power */
    pos += snprintf(line + pos, sizeof(line) - pos,
        "\"power\":{"
        "\"dc_voltage_v\":%.1f,\"dc_current_a\":%.2f,"
        "\"ups_voltage_v\":%.1f,\"ups_current_a\":%.2f,"
        "\"v3v3_voltage_v\":%.2f,\"v3v3_current_a\":%.2f},"
        "\"environment\":{"
        "\"internal_temp_c\":%.1f,\"internal_humidity_rh\":%.1f,"
        "\"external_temp_c\":%.1f,\"external_humidity_rh\":%.1f},"
        "\"imu\":{"
        "\"acc_x_mg\":%d,\"acc_y_mg\":%d,\"acc_z_mg\":%d,"
        "\"gyro_x_mdps\":%d,\"gyro_y_mdps\":%d,\"gyro_z_mdps\":%d,"
        "\"valid\":%s}",
        (double)status->power.dc_bus_v, (double)status->power.dc_current_a,
        (double)status->power.ups_bus_v, (double)status->power.ups_current_a,
        (double)status->power.sys3v3_v, (double)status->power.sys3v3_current_a,
        (double)status->env.internal_temp_c, (double)status->env.internal_rh,
        (double)status->env.external_temp_c, (double)status->env.external_rh,
        status->imu.acc_x_mg, status->imu.acc_y_mg, status->imu.acc_z_mg,
        status->imu.gyro_x_mdps, status->imu.gyro_y_mdps, status->imu.gyro_z_mdps,
        status->imu.valid ? "true" : "false");

    /* Remote nodes */
    remote_node_info_t nodes[NODE_REGISTRY_MAX_NODES];
    uint8_t node_count = node_registry_snapshot(nodes, NODE_REGISTRY_MAX_NODES);

    /* Safety: ensure buffer space remains before writing nodes */
    if (pos >= 0 && pos < (int)sizeof(line) - 128) {
        pos += snprintf(line + pos, sizeof(line) - pos, "},\"remote_nodes\":[");
    }

    for (uint8_t i = 0; i < node_count; i++) {
        /* Safety guard: stop if buffer nearly full */
        if (pos < 0 || pos >= (int)sizeof(line) - 256) {
            osal_printk("[SS928_UART] status_report buffer full at node %u/%u, truncating.\r\n",
                        i, node_count);
            break;
        }

        const remote_node_info_t *n = &nodes[i];
        const char *led_str2 = (n->led_state == 2) ? "blinking" :
                               (n->led_state == 1) ? "on" : "off";
        const char *chg_str = (n->last_status.charger_state == 1) ? "charging" :
                              (n->last_status.charger_state == 2) ? "full" :
                              (n->last_status.charger_state == 3) ? "fault" :
                              (n->last_status.charger_state == 4) ? "standby" : "unknown";

        if (i > 0 && pos < (int)sizeof(line) - 2) {
            pos += snprintf(line + pos, sizeof(line) - pos, ",");
        }

        pos += snprintf(line + pos, sizeof(line) - pos,
            "{\"node_id\":\"node_%03u\",\"online\":%s,"
            "\"last_ack_seq\":%lu,\"led_state\":\"%s\",\"rssi\":%d,"
            "\"fault_flags\":%lu,"
            "\"power\":{\"solar_bus_v\":%.1f,\"solar_current_ma\":%d,"
            "\"battery_bus_v\":%.1f,\"system_current_ma\":%d,"
            "\"v3v3_bus_v\":%.2f,\"v3v3_current_ma\":%d},"
            "\"environment\":{\"board_temperature_c\":%.1f,"
            "\"board_humidity_rh\":%.1f},"
            "\"imu\":{\"acc_x_mg\":%d,\"acc_y_mg\":%d,\"acc_z_mg\":%d,"
            "\"gyro_x_mdps\":%d,\"gyro_y_mdps\":%d,\"gyro_z_mdps\":%d,"
            "\"valid\":%s},"
            "\"charger\":{\"chg_stat1_level\":%u,\"chg_stat2_level\":%u,"
            "\"charger_state\":\"%s\",\"charger_disable_cmd\":%u}}",
            (unsigned int)n->node_id, n->online ? "true" : "false",
            (unsigned long)n->last_ack_seq, led_str2, (int)n->rssi,
            (unsigned long)n->fault_flags,
            (double)(n->last_status.solar_mv / 1000.0f), n->last_status.solar_ma,
            (double)(n->last_status.battery_mv / 1000.0f), n->last_status.system_ma,
            (double)(n->last_status.sys3v3_mv / 1000.0f), n->last_status.sys3v3_ma,
            (double)(n->last_status.board_temp_c_x100 / 100.0f),
            (double)(n->last_status.board_rh_x100 / 100.0f),
            n->last_status.acc_x_mg, n->last_status.acc_y_mg, n->last_status.acc_z_mg,
            n->last_status.gyro_x_mdps, n->last_status.gyro_y_mdps, n->last_status.gyro_z_mdps,
            n->last_status.imu_valid ? "true" : "false",
            n->last_status.chg_stat1_level, n->last_status.chg_stat2_level,
            chg_str, n->last_status.charger_disable_cmd);
    }

    /* Close JSON — always null-terminate at buffer end */
    if (pos >= 0 && pos < (int)sizeof(line) - 4) {
        pos += snprintf(line + pos, sizeof(line) - pos, "]}}");
    } else {
        /* Truncated — overwrite last few bytes with closing, ensure null */
        int safe_pos = (int)sizeof(line) - 8;
        if (safe_pos < 0) safe_pos = 0;
        snprintf(line + safe_pos, sizeof(line) - safe_pos, "]}}");
        pos = sizeof(line) - 1;
    }
    line[sizeof(line) - 1] = '\0';

    return ss928_uart_send_line(line);
}

/* ============================================================================
 * RX Task
 * ============================================================================ */

void *ss928_uart_rx_task(const char *arg)
{
    unused(arg);

    if (!g_initialized) {
        osal_printk("[SS928_UART_RX] UART not initialized, exiting.\r\n");
        return NULL;
    }

    char line[CONFIG_SS928_UART_LINE_MAX];
    uint32_t pos = 0;

    osal_printk("[SS928_UART_RX] Task started.\r\n");

    while (1) {
        uint8_t rx_buf[128];
        int32_t rx_len = uart2_read_bytes(rx_buf, sizeof(rx_buf));

        for (int32_t i = 0; i < rx_len; i++) {
            uint8_t ch = rx_buf[i];
            if (ch == '\n') {
                /* Complete line received */
                line[pos] = '\0';

                /* Strip trailing \r if present */
                if (pos > 0 && line[pos - 1] == '\r') {
                    line[pos - 1] = '\0';
                }

                if (pos > 0) {
                    ss928_protocol_handle_line(line);
                }
                pos = 0;
            } else if (ch != '\r') {
                if (pos < sizeof(line) - 1) {
                    line[pos++] = (char)ch;
                } else {
                    /* Line too long — discard and report overflow */
                    osal_printk("[SS928_UART_RX] Line overflow, discarding.\r\n");
                    ss928_uart_send_error("", "uart_line_overflow",
                                          "UART line exceeds max length");
                    pos = 0;
                }
            }
        }

        if (rx_len <= 0) {
            osal_msleep(1);
        }
    }

    return NULL;
}

/* ============================================================================
 * Status Report Task
 * ============================================================================ */

void *ss928_uart_status_task(const char *arg)
{
    unused(arg);

    osal_printk("[SS928_STATUS] Task started.\r\n");
    osal_msleep(2000);  /* Wait for system to stabilize */

    while (1) {
        /* Check for sequence timeout before sending status */
        measure_sequence_check_timeout();

        ss928_uart_send_status_report();
        osal_msleep(CONFIG_SS928_STATUS_REPORT_PERIOD_MS);
    }

    return NULL;
}
