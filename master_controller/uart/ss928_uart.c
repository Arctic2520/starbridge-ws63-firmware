/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SS928 UART2 communication implementation.
 *              - Protects shared 4 KB status report formatting buffer under
 *                g_uart_tx_mutex to prevent 8 KB LiteOS task stack overflow.
 *              - Uses integer fixed-point formatting instead of printf("%f").
 *              - Provides non-blocking event ring queue for SLE callbacks.
 */

#include <string.h>
#include <stdio.h>
#include "soc_osal.h"
#include "osal_mutex.h"
#include "uart.h"
#include "errcode.h"
#include "board_bmh63_pins.h"
#include "ss928_uart.h"
#include "../protocol/ss928_protocol.h"
#include "../sle/node_registry.h"
#include "sensor_manager.h"
#include "../control/measure_sequence.h"
#include "json_lite.h"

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

#ifndef CONFIG_SS928_UART_BAUDRATE
#define CONFIG_SS928_UART_BAUDRATE           115200
#endif
#ifndef CONFIG_SS928_STATUS_REPORT_PERIOD_MS
#define CONFIG_SS928_STATUS_REPORT_PERIOD_MS 5000
#endif
#ifndef CONFIG_SS928_UART_LINE_MAX
#define CONFIG_SS928_UART_LINE_MAX           1024
#endif
#ifndef CONFIG_SS928_UART_RX_BUFFER_SIZE
#define CONFIG_SS928_UART_RX_BUFFER_SIZE     1024
#endif

#define PENDING_EVENT_RING_SIZE              8U

typedef struct {
    bool valid;
    char task_id[SS928_TASK_ID_MAX_LEN];
    char event[40];
    uint16_t node_id;
    uint32_t cmd_seq;
    bool ack;
    uint8_t led_state;
} pending_seq_event_t;

static bool g_initialized = false;
static uint32_t g_uart_seq = 1;
static uint8_t g_uart_rx_buff[CONFIG_SS928_UART_RX_BUFFER_SIZE];
static osal_mutex g_uart_tx_mutex;

/* Shared static formatting buffers guarded by g_uart_tx_mutex (avoids 4.6 KB stack frame) */
static char g_status_report_buf[4096];
static remote_node_info_t g_status_nodes_buf[NODE_REGISTRY_MAX_NODES];

/* Lock-free single-producer/single-consumer ring for SLE callback events */
static pending_seq_event_t g_event_ring[PENDING_EVENT_RING_SIZE];
static volatile uint8_t g_event_head = 0;
static volatile uint8_t g_event_tail = 0;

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

static bool uart2_write_line_locked(const char *json_line)
{
    uint32_t len = (uint32_t)strlen(json_line);
    if (!uart2_write_bytes((const uint8_t *)json_line, len)) {
        osal_printk("[SS928_UART] TX failed.\r\n");
        return false;
    }
    uint8_t nl = '\n';
    if (!uart2_write_bytes(&nl, 1)) {
        osal_printk("[SS928_UART] TX newline failed.\r\n");
        return false;
    }
    return true;
}

static uint32_t next_uart_seq(void)
{
    /* Protected when called inside g_uart_tx_mutex; atomic enough on 32-bit RISC-V */
    return __atomic_fetch_add(&g_uart_seq, 1U, __ATOMIC_RELAXED);
}

static void drain_pending_events(void)
{
    while (g_event_tail != g_event_head) {
        pending_seq_event_t ev = g_event_ring[g_event_tail];
        g_event_ring[g_event_tail].valid = false;
        g_event_tail = (uint8_t)((g_event_tail + 1U) % PENDING_EVENT_RING_SIZE);
        if (ev.valid) {
            (void)ss928_uart_send_sequence_event(
                ev.task_id, ev.event, ev.node_id, ev.cmd_seq, ev.ack, ev.led_state);
        }
    }
}

bool ss928_uart_init(void)
{
    if (osal_mutex_init(&g_uart_tx_mutex) != OSAL_SUCCESS) {
        osal_printk("[SS928_UART] TX mutex init failed.\r\n");
        return false;
    }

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

    errcode_t ret = uapi_uart_init(UART_BUS_SS928, &pin_config, &attr, NULL, &buffer_config);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SS928_UART] Init failed, ret=%d\r\n", (int)ret);
        return false;
    }

    g_initialized = true;
    g_uart_seq = 1;
    g_event_head = 0;
    g_event_tail = 0;

    osal_printk("[SS928_UART] Initialized UART2 at %lu baud, 8N1 (TX=GPIO08 RX=GPIO07).\r\n",
                (unsigned long)CONFIG_SS928_UART_BAUDRATE);

    char boot_msg[128];
    snprintf(boot_msg, sizeof(boot_msg),
             "{\"type\":\"uart_boot\",\"src\":\"ws63_master\",\"dst\":\"ss928\",\"baud\":%lu}",
             (unsigned long)CONFIG_SS928_UART_BAUDRATE);
    (void)ss928_uart_send_line(boot_msg);
    return true;
}

bool ss928_uart_send_line(const char *json_line)
{
    if (!g_initialized || json_line == NULL || json_line[0] == '\0') {
        return false;
    }

    if (osal_mutex_lock(&g_uart_tx_mutex) != OSAL_SUCCESS) {
        return false;
    }
    bool ok = uart2_write_line_locked(json_line);
    osal_mutex_unlock(&g_uart_tx_mutex);
    return ok;
}

bool ss928_uart_send_ack(const char *task_id, uint32_t ack_for_seq,
                         const char *ack_for, const char *status)
{
    char line[512];
    uint32_t seq = next_uart_seq();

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
    uint32_t seq = next_uart_seq();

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
    uint32_t seq = next_uart_seq();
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

void ss928_uart_enqueue_sequence_event(const char *task_id, const char *event,
                                       uint16_t node_id, uint32_t cmd_seq,
                                       bool ack, uint8_t led_state)
{
    uint8_t next_head = (uint8_t)((g_event_head + 1U) % PENDING_EVENT_RING_SIZE);
    if (next_head == g_event_tail) {
        osal_printk("[SS928_UART] Event ring full, dropping %s\r\n", event ? event : "");
        return;
    }

    pending_seq_event_t *slot = &g_event_ring[g_event_head];
    memset(slot, 0, sizeof(*slot));
    snprintf(slot->task_id, sizeof(slot->task_id), "%s", task_id ? task_id : "");
    snprintf(slot->event, sizeof(slot->event), "%s", event ? event : "unknown");
    slot->node_id = node_id;
    slot->cmd_seq = cmd_seq;
    slot->ack = ack;
    slot->led_state = led_state;
    slot->valid = true;
    g_event_head = next_head;
}

bool ss928_uart_send_status_report(void)
{
    if (!g_initialized) {
        return false;
    }

    system_status_t status;
    bool has_status = sensor_manager_get_status_snapshot(&status);

    char task_id[SS928_TASK_ID_MAX_LEN];
    measure_sequence_copy_task_id(task_id, sizeof(task_id));

    if (osal_mutex_lock(&g_uart_tx_mutex) != OSAL_SUCCESS) {
        return false;
    }

    uint32_t seq = next_uart_seq();
    uint8_t node_count = node_registry_snapshot(g_status_nodes_buf, NODE_REGISTRY_MAX_NODES);

    if (!has_status) {
        snprintf(g_status_report_buf, sizeof(g_status_report_buf),
            "{\"type\":\"status_report\",\"seq\":%lu,\"task_id\":\"%s\","
            "\"src\":\"ws63_master\",\"dst\":\"ss928\",\"timestamp\":0,"
            "\"data\":{\"master\":{\"device_id\":\"ws63_master001\","
            "\"sle_state\":\"init\",\"wifi_debug\":\"init\","
            "\"fault_flags\":0},\"remote_nodes\":[]}}",
            (unsigned long)seq, task_id);
        bool ok_min = uart2_write_line_locked(g_status_report_buf);
        osal_mutex_unlock(&g_uart_tx_mutex);
        return ok_min;
    }

    const char *sle_str = (status.sle_state == SLE_STATE_CONNECTED) ? "connected" :
                          (status.sle_state == SLE_STATE_ADVERTISING) ? "advertising" :
                          (status.sle_state == SLE_STATE_ERROR) ? "error" : "off";
    const char *wifi_str = (status.wifi_state == WIFI_STATE_AP_ACTIVE) ? "ap_active" :
                           (status.wifi_state == WIFI_STATE_ERROR) ? "error" : "off";

    char dc_v[16], dc_a[16], ups_v[16], ups_a[16], sys_v[16], sys_a[16];
    char t_in[16], rh_in[16], t_ex[16], rh_ex[16];

    json_lite_format_fixed_1(dc_v, sizeof(dc_v), (int32_t)(status.power.dc_bus_v * 10.0f));
    json_lite_format_fixed_2(dc_a, sizeof(dc_a), (int32_t)(status.power.dc_current_a * 100.0f));
    json_lite_format_fixed_1(ups_v, sizeof(ups_v), (int32_t)(status.power.ups_bus_v * 10.0f));
    json_lite_format_fixed_2(ups_a, sizeof(ups_a), (int32_t)(status.power.ups_current_a * 100.0f));
    json_lite_format_fixed_2(sys_v, sizeof(sys_v), (int32_t)(status.power.sys3v3_v * 100.0f));
    json_lite_format_fixed_2(sys_a, sizeof(sys_a), (int32_t)(status.power.sys3v3_current_a * 100.0f));
    json_lite_format_fixed_1(t_in, sizeof(t_in), (int32_t)(status.env.internal_temp_c * 10.0f));
    json_lite_format_fixed_1(rh_in, sizeof(rh_in), (int32_t)(status.env.internal_rh * 10.0f));
    json_lite_format_fixed_1(t_ex, sizeof(t_ex), (int32_t)(status.env.external_temp_c * 10.0f));
    json_lite_format_fixed_1(rh_ex, sizeof(rh_ex), (int32_t)(status.env.external_rh * 10.0f));

    int pos = snprintf(g_status_report_buf, sizeof(g_status_report_buf),
        "{\"type\":\"status_report\",\"seq\":%lu,\"task_id\":\"%s\","
        "\"src\":\"ws63_master\",\"dst\":\"ss928\",\"timestamp\":0,"
        "\"data\":{\"master\":{"
        "\"device_id\":\"ws63_master001\","
        "\"sle_state\":\"%s\",\"wifi_debug\":\"%s\","
        "\"fault_flags\":%lu,"
        "\"power\":{"
        "\"dc_voltage_v\":%s,\"dc_current_a\":%s,"
        "\"ups_voltage_v\":%s,\"ups_current_a\":%s,"
        "\"v3v3_voltage_v\":%s,\"v3v3_current_a\":%s},"
        "\"environment\":{"
        "\"internal_temp_c\":%s,\"internal_humidity_rh\":%s,"
        "\"external_temp_c\":%s,\"external_humidity_rh\":%s},"
        "\"imu\":{"
        "\"acc_x_mg\":%d,\"acc_y_mg\":%d,\"acc_z_mg\":%d,"
        "\"gyro_x_mdps\":%d,\"gyro_y_mdps\":%d,\"gyro_z_mdps\":%d,"
        "\"valid\":%s}"
        "},\"remote_nodes\":[",
        (unsigned long)seq, task_id, sle_str, wifi_str,
        (unsigned long)status.fault_flags,
        dc_v, dc_a, ups_v, ups_a, sys_v, sys_a,
        t_in, rh_in, t_ex, rh_ex,
        status.imu.acc_x_mg, status.imu.acc_y_mg, status.imu.acc_z_mg,
        status.imu.gyro_x_mdps, status.imu.gyro_y_mdps, status.imu.gyro_z_mdps,
        status.imu.valid ? "true" : "false");

    for (uint8_t i = 0; i < node_count; i++) {
        if (pos < 0 || pos >= (int)sizeof(g_status_report_buf) - 320) {
            osal_printk("[SS928_UART] status_report buffer full at node %u/%u.\r\n", i, node_count);
            break;
        }

        const remote_node_info_t *n = &g_status_nodes_buf[i];
        const char *led_str = (n->led_state == 2) ? "blinking" :
                              (n->led_state == 1) ? "on" : "off";
        const char *chg_str = (n->last_status.charger_state == 1) ? "charging" :
                              (n->last_status.charger_state == 2) ? "full" :
                              (n->last_status.charger_state == 3) ? "fault" :
                              (n->last_status.charger_state == 4) ? "standby" : "unknown";

        char sol_v[16], bat_v[16], v33_v[16], bt_c[16], brh[16];
        json_lite_format_fixed_1(sol_v, sizeof(sol_v), (int32_t)n->last_status.solar_mv / 100);
        json_lite_format_fixed_1(bat_v, sizeof(bat_v), (int32_t)n->last_status.battery_mv / 100);
        json_lite_format_fixed_2(v33_v, sizeof(v33_v), (int32_t)n->last_status.sys3v3_mv / 10);
        json_lite_format_fixed_1(bt_c, sizeof(bt_c), (int32_t)n->last_status.board_temp_c_x100 / 10);
        json_lite_format_fixed_1(brh, sizeof(brh), (int32_t)n->last_status.board_rh_x100 / 10);

        if (i > 0) {
            pos += snprintf(g_status_report_buf + pos, sizeof(g_status_report_buf) - pos, ",");
        }

        pos += snprintf(g_status_report_buf + pos, sizeof(g_status_report_buf) - pos,
            "{\"node_id\":\"node_%03u\",\"online\":%s,"
            "\"last_ack_seq\":%lu,\"led_state\":\"%s\",\"rssi\":%d,"
            "\"fault_flags\":%lu,"
            "\"power\":{\"solar_bus_v\":%s,\"solar_current_ma\":%d,"
            "\"battery_bus_v\":%s,\"system_current_ma\":%d,"
            "\"v3v3_bus_v\":%s,\"v3v3_current_ma\":%d},"
            "\"environment\":{\"board_temperature_c\":%s,"
            "\"board_humidity_rh\":%s},"
            "\"imu\":{\"acc_x_mg\":%d,\"acc_y_mg\":%d,\"acc_z_mg\":%d,"
            "\"gyro_x_mdps\":%d,\"gyro_y_mdps\":%d,\"gyro_z_mdps\":%d,"
            "\"valid\":%s},"
            "\"charger\":{\"chg_stat1_level\":%u,\"chg_stat2_level\":%u,"
            "\"charger_state\":\"%s\",\"charger_disable_cmd\":%u}}",
            (unsigned int)n->node_id, n->online ? "true" : "false",
            (unsigned long)n->last_ack_seq, led_str, (int)n->rssi,
            (unsigned long)n->fault_flags,
            sol_v, n->last_status.solar_ma,
            bat_v, n->last_status.system_ma,
            v33_v, n->last_status.sys3v3_ma,
            bt_c, brh,
            n->last_status.acc_x_mg, n->last_status.acc_y_mg, n->last_status.acc_z_mg,
            n->last_status.gyro_x_mdps, n->last_status.gyro_y_mdps, n->last_status.gyro_z_mdps,
            n->last_status.imu_valid ? "true" : "false",
            n->last_status.chg_stat1_level, n->last_status.chg_stat2_level,
            chg_str, n->last_status.charger_disable_cmd);
    }

    if (pos >= 0 && pos < (int)sizeof(g_status_report_buf) - 4) {
        snprintf(g_status_report_buf + pos, sizeof(g_status_report_buf) - pos, "]}}");
    } else {
        snprintf(g_status_report_buf + sizeof(g_status_report_buf) - 8, 8, "]}}");
    }
    g_status_report_buf[sizeof(g_status_report_buf) - 1] = '\0';

    bool ok = uart2_write_line_locked(g_status_report_buf);
    osal_mutex_unlock(&g_uart_tx_mutex);
    return ok;
}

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
        drain_pending_events();

        uint8_t rx_buf[128];
        int32_t rx_len = uart2_read_bytes(rx_buf, sizeof(rx_buf));

        for (int32_t i = 0; i < rx_len; i++) {
            uint8_t ch = rx_buf[i];
            if (ch == '\n') {
                line[pos] = '\0';
                if (pos > 0 && line[pos - 1] == '\r') {
                    line[pos - 1] = '\0';
                }
                if (pos > 0) {
                    (void)ss928_protocol_handle_line(line);
                }
                pos = 0;
            } else if (ch != '\r') {
                if (pos < sizeof(line) - 1) {
                    line[pos++] = (char)ch;
                } else {
                    osal_printk("[SS928_UART_RX] Line overflow, discarding.\r\n");
                    (void)ss928_uart_send_error("", "uart_line_overflow",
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

void *ss928_uart_status_task(const char *arg)
{
    unused(arg);

    osal_printk("[SS928_STATUS] Task started.\r\n");
    osal_msleep(2000);

    while (1) {
        drain_pending_events();
        (void)measure_sequence_check_timeout();
        (void)ss928_uart_send_status_report();
        osal_msleep(CONFIG_SS928_STATUS_REPORT_PERIOD_MS);
    }

    return NULL;
}
