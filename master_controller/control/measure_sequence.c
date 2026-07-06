/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Measurement sequence controller implementation.
 *              Translates SS928 sequence commands to SLE LED sequence packets.
 */

#include <string.h>
#include <stdio.h>
#include "soc_osal.h"
#include "tcxo.h"
#include "measure_sequence.h"
#include "../protocol/ss928_protocol.h"
#include "../sle/sle_packet.h"
#include "../sle/sle_remote_cmd.h"
#include "../sle/node_registry.h"
#include "../uart/ss928_uart.h"

/* ============================================================================
 * Default Configuration
 * ============================================================================ */
#ifndef CONFIG_SEQUENCE_DEFAULT_LED_ON_MS
#define CONFIG_SEQUENCE_DEFAULT_LED_ON_MS  300
#endif
#ifndef CONFIG_SEQUENCE_DEFAULT_PRESTART_DELAY_MS
#define CONFIG_SEQUENCE_DEFAULT_PRESTART_DELAY_MS 200
#endif

#define MIN(a, b)  ((a) < (b) ? (a) : (b))

/* ============================================================================
 * Static State
 * ============================================================================ */
static bool g_sequence_running = false;
static char g_task_id[SS928_TASK_ID_MAX_LEN];
static uint32_t g_task_hash = 0;
static uint16_t g_target_node_ids[SS928_MAX_TARGET_NODES];
static uint8_t g_target_node_count = 0;
static uint32_t g_led_period_ms = 0;
static uint16_t g_led_on_ms = 0;
static uint32_t g_duration_ms = 0;
static uint32_t g_sequence_start_ms = 0;  /* Timestamp when sequence started */

/* Command sequence counter — shared across all sequence commands */
static uint32_t g_cmd_seq = 0;

/* ============================================================================
 * Public API
 * ============================================================================ */

bool measure_sequence_init(void)
{
    g_sequence_running = false;
    memset(g_task_id, 0, sizeof(g_task_id));
    g_task_hash = 0;
    g_target_node_count = 0;
    memset(g_target_node_ids, 0, sizeof(g_target_node_ids));
    g_led_period_ms = 0;
    g_led_on_ms = 0;
    g_duration_ms = 0;

    osal_printk("[MEASURE_SEQ] Initialized.\r\n");
    return true;
}

bool measure_sequence_start(const ss928_sequence_cmd_t *cmd)
{
    if (cmd == NULL) return false;

    /* Validate basic parameters */
    if (cmd->seconds <= 0) {
        osal_printk("[MEASURE_SEQ] Invalid seconds=%d\r\n", cmd->seconds);
        ss928_uart_send_error(cmd->task_id, "param_invalid", "seconds must be > 0");
        return false;
    }

    /* Apply defaults */
    uint32_t period_ms = cmd->led_period_ms;
    if (period_ms == 0) {
        period_ms = (uint32_t)cmd->seconds * 1000;
    }

    uint16_t on_time_ms = cmd->led_on_ms;
    if (on_time_ms == 0) {
        uint32_t default_on = CONFIG_SEQUENCE_DEFAULT_LED_ON_MS;
        if (default_on > period_ms / 3) default_on = period_ms / 3;
        if (default_on < 10) default_on = 10; /* Minimum 10ms */
        on_time_ms = (uint16_t)default_on;
    }

    uint16_t start_delay_ms = cmd->led_start_delay_ms;

    uint32_t duration_ms = 0;
    if (cmd->duration > 0) {
        duration_ms = (uint32_t)cmd->duration * 1000;
    }

    /* Validate on_time_ms < period_ms */
    if (on_time_ms >= period_ms) {
        osal_printk("[MEASURE_SEQ] on_time_ms (%u) >= period_ms (%lu), invalid.\r\n",
                    on_time_ms, (unsigned long)period_ms);
        ss928_uart_send_error(cmd->task_id, "param_invalid",
                              "on_time_ms must be less than period_ms");
        return false;
    }

    /* Save state */
    snprintf(g_task_id, sizeof(g_task_id), "%s", cmd->task_id);
    g_task_hash = ss928_protocol_task_hash(cmd->task_id);
    g_led_period_ms = period_ms;
    g_led_on_ms = on_time_ms;
    g_duration_ms = duration_ms;

    /* Copy target nodes */
    g_target_node_count = cmd->target_node_count;
    if (g_target_node_count > SS928_MAX_TARGET_NODES) {
        g_target_node_count = SS928_MAX_TARGET_NODES;
    }
    memcpy(g_target_node_ids, cmd->target_node_ids,
           g_target_node_count * sizeof(uint16_t));

    osal_printk("[MEASURE_SEQ] START: task=%s hash=0x%08lx period=%lu on=%u dur=%lu nodes=%u\r\n",
                g_task_id, (unsigned long)g_task_hash,
                (unsigned long)period_ms, on_time_ms,
                (unsigned long)duration_ms, g_target_node_count);

    /* Send LED_SEQ_START to target nodes via SLE */
    bool any_sent = false;
    bool all_sent = true;
    for (uint8_t i = 0; i < g_target_node_count; i++) {
        uint16_t node_id = g_target_node_ids[i];
        uint32_t cmd_seq_out = 0;
        uint32_t actual_seq;
        bool ok = false;

        bool is_broadcast = (node_id == SLE_TARGET_BROADCAST);

        if (is_broadcast) {
            /* Build broadcast packet */
            led_sequence_cmd_packet_t pkt;
            g_cmd_seq++;
            sle_packet_build_led_sequence_cmd(&pkt, g_cmd_seq, g_task_hash,
                                              node_id, LED_SEQ_CMD_START,
                                              period_ms, on_time_ms,
                                              duration_ms, start_delay_ms,
                                              (uint8_t)cmd->extraction_mode);
            ok = sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));
            actual_seq = g_cmd_seq;
        } else {
            ok = sle_remote_send_sequence_start(node_id, g_task_hash,
                                                period_ms, on_time_ms,
                                                duration_ms, start_delay_ms,
                                                (uint8_t)cmd->extraction_mode,
                                                &cmd_seq_out);
            actual_seq = (cmd_seq_out > 0) ? cmd_seq_out : g_cmd_seq;
        }

        any_sent |= ok;
        if (!ok) all_sent = false;

        if (ok) {
            /* Send sequence_event to SS928 using the actual cmd_seq sent */
            ss928_uart_send_sequence_event(g_task_id,
                is_broadcast ? "led_seq_start_broadcast_sent" : "led_seq_start_sent",
                node_id, actual_seq, true, 2 /* blinking */);
        }
    }

    if (!any_sent) {
        osal_printk("[MEASURE_SEQ] Failed to send LED_SEQ_START to any node.\r\n");
        ss928_uart_send_error(g_task_id, "REMOTE_NODE_OFFLINE",
                              "Could not send LED_SEQ_START via SLE");
        return false;
    }

    if (!all_sent) {
        osal_printk("[MEASURE_SEQ] Partial send: some nodes did not receive.\r\n");
        ss928_uart_send_sequence_event(g_task_id, "led_seq_start_partial_sent",
                                       0, 0, false, 2);
    }

    /* Record start time for duration auto-stop */
    g_sequence_start_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);

    g_sequence_running = true;
    return true;
}

bool measure_sequence_stop(const char *task_id, const char *reason)
{
    if (task_id == NULL) return false;

    osal_printk("[MEASURE_SEQ] STOP: task=%s reason=%s\r\n",
                task_id, reason ? reason : "");

    /* Send LED_SEQ_STOP to all target nodes */
    for (uint8_t i = 0; i < g_target_node_count; i++) {
        uint16_t node_id = g_target_node_ids[i];
        uint32_t cmd_seq_out = 0;
        uint32_t actual_seq;
        bool ok = false;

        bool is_broadcast = (node_id == SLE_TARGET_BROADCAST);

        if (is_broadcast) {
            led_sequence_cmd_packet_t pkt;
            g_cmd_seq++;
            sle_packet_build_led_sequence_cmd(&pkt, g_cmd_seq, g_task_hash,
                                              node_id, LED_SEQ_CMD_STOP,
                                              0, 0, 0, 0, 0);
            ok = sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));
            actual_seq = g_cmd_seq;
        } else {
            ok = sle_remote_send_sequence_stop(node_id, g_task_hash, &cmd_seq_out);
            actual_seq = (cmd_seq_out > 0) ? cmd_seq_out : g_cmd_seq;
        }

        /* Send sequence_event with actual cmd_seq */
        ss928_uart_send_sequence_event(g_task_id,
            ok ? "led_seq_stop_sent" : "led_seq_stop_send_failed",
            node_id, actual_seq, ok, 0 /* off */);
    }

    /* Reset state */
    g_sequence_running = false;
    memset(g_task_id, 0, sizeof(g_task_id));
    g_task_hash = 0;
    g_target_node_count = 0;

    /* Send immediate status report */
    ss928_uart_send_status_report();

    return true;
}

bool measure_sequence_emergency_off(void)
{
    osal_printk("[MEASURE_SEQ] EMERGENCY OFF!\r\n");

    /* Broadcast LED_SEQ_CMD_OFF to all */
    led_sequence_cmd_packet_t pkt;
    g_cmd_seq++;
    sle_packet_build_led_sequence_cmd(&pkt, g_cmd_seq, 0,
                                      SLE_TARGET_BROADCAST, LED_SEQ_CMD_OFF,
                                      0, 0, 0, 0, 0);
    sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));

    /* Reset state */
    g_sequence_running = false;
    memset(g_task_id, 0, sizeof(g_task_id));
    g_task_hash = 0;
    g_target_node_count = 0;

    /* Send error to SS928 */
    ss928_uart_send_error("", "emergency_off", "Emergency off executed");

    return true;
}

bool measure_sequence_is_running(void)
{
    return g_sequence_running;
}

const char *measure_sequence_get_task_id(void)
{
    return g_task_id;
}

/* ============================================================================
 * Timeout Check — auto-stop when duration expires
 * Called periodically (e.g. from status task or a dedicated timer).
 * ============================================================================ */

bool measure_sequence_check_timeout(void)
{
    if (!g_sequence_running) return false;
    if (g_duration_ms == 0) return false; /* Indefinite, no timeout */

    uint32_t now_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);
    uint32_t elapsed = now_ms - g_sequence_start_ms;

    /* Add 1000ms grace period to account for timing jitter */
    if (elapsed >= (g_duration_ms + 1000)) {
        osal_printk("[MEASURE_SEQ] Sequence duration expired (elapsed=%lums, dur=%lums). Auto-stop.\r\n",
                    (unsigned long)elapsed, (unsigned long)g_duration_ms);

        /* Auto-stop: send LED_SEQ_STOP to all nodes */
        for (uint8_t i = 0; i < g_target_node_count; i++) {
            uint16_t node_id = g_target_node_ids[i];

            if (node_id == SLE_TARGET_BROADCAST) {
                led_sequence_cmd_packet_t pkt;
                g_cmd_seq++;
                sle_packet_build_led_sequence_cmd(&pkt, g_cmd_seq, g_task_hash,
                                                  node_id, LED_SEQ_CMD_STOP,
                                                  0, 0, 0, 0, 0);
                sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));
            } else {
                sle_remote_send_sequence_stop(node_id, g_task_hash, NULL);
            }
        }

        /* Send sequence_event to SS928 */
        ss928_uart_send_sequence_event(g_task_id, "duration_timeout",
                                       0, 0, false, 0);

        /* Reset state */
        g_sequence_running = false;
        memset(g_task_id, 0, sizeof(g_task_id));
        g_task_hash = 0;
        g_target_node_count = 0;

        /* Send immediate status report */
        ss928_uart_send_status_report();

        return true;
    }

    return false;
}
