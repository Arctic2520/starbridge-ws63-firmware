/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Thread-safe measurement sequence controller implementation.
 *              Translates SS928 sequence commands into SLE LED sequence frames.
 */

#include <string.h>
#include <stdio.h>
#include "soc_osal.h"
#include "osal_mutex.h"
#include "tcxo.h"
#include "measure_sequence.h"
#include "../protocol/ss928_protocol.h"
#include "sle_packet.h"
#include "../sle/sle_remote_cmd.h"
#include "../sle/node_registry.h"
#include "../uart/ss928_uart.h"

#ifndef CONFIG_SEQUENCE_DEFAULT_LED_ON_MS
#define CONFIG_SEQUENCE_DEFAULT_LED_ON_MS         300
#endif
#ifndef CONFIG_SEQUENCE_DEFAULT_PRESTART_DELAY_MS
#define CONFIG_SEQUENCE_DEFAULT_PRESTART_DELAY_MS 200
#endif

static osal_mutex g_seq_mutex;
static bool g_seq_mutex_ready = false;

static bool g_sequence_running = false;
static char g_task_id[SS928_TASK_ID_MAX_LEN];
static uint32_t g_task_hash = 0;
static uint16_t g_target_node_ids[SS928_MAX_TARGET_NODES];
static uint8_t g_target_node_count = 0;
static uint32_t g_led_period_ms = 0;
static uint16_t g_led_on_ms = 0;
static uint32_t g_duration_ms = 0;
static uint32_t g_sequence_start_ms = 0;
static uint32_t g_cmd_seq = 0;

static void seq_lock(void)
{
    if (g_seq_mutex_ready) {
        (void)osal_mutex_lock(&g_seq_mutex);
    }
}

static void seq_unlock(void)
{
    if (g_seq_mutex_ready) {
        osal_mutex_unlock(&g_seq_mutex);
    }
}

bool measure_sequence_init(void)
{
    if (!g_seq_mutex_ready && osal_mutex_init(&g_seq_mutex) == OSAL_SUCCESS) {
        g_seq_mutex_ready = true;
    }

    seq_lock();
    g_sequence_running = false;
    memset(g_task_id, 0, sizeof(g_task_id));
    g_task_hash = 0;
    g_target_node_count = 0;
    memset(g_target_node_ids, 0, sizeof(g_target_node_ids));
    g_led_period_ms = 0;
    g_led_on_ms = 0;
    g_duration_ms = 0;
    seq_unlock();

    osal_printk("[MEASURE_SEQ] Initialized.\r\n");
    return true;
}

bool measure_sequence_start(const ss928_sequence_cmd_t *cmd)
{
    if (cmd == NULL) return false;

    if (cmd->seconds <= 0 && cmd->led_period_ms == 0) {
        osal_printk("[MEASURE_SEQ] Invalid seconds=%d\r\n", cmd->seconds);
        ss928_uart_send_error(cmd->task_id, "param_invalid", "seconds must be > 0");
        return false;
    }

    uint32_t period_ms = cmd->led_period_ms;
    if (period_ms == 0) {
        period_ms = (uint32_t)cmd->seconds * 1000U;
    }

    uint16_t on_time_ms = cmd->led_on_ms;
    if (on_time_ms == 0) {
        uint32_t default_on = CONFIG_SEQUENCE_DEFAULT_LED_ON_MS;
        if (default_on > period_ms / 3U) default_on = period_ms / 3U;
        if (default_on < 10U) default_on = 10U;
        on_time_ms = (uint16_t)default_on;
    }

    uint16_t start_delay_ms = cmd->led_start_delay_ms;
    uint32_t duration_ms = (cmd->duration > 0) ? ((uint32_t)cmd->duration * 1000U) : 0U;

    if (on_time_ms >= period_ms) {
        osal_printk("[MEASURE_SEQ] on_time_ms (%u) >= period_ms (%lu), invalid.\r\n",
                    on_time_ms, (unsigned long)period_ms);
        ss928_uart_send_error(cmd->task_id, "param_invalid",
                              "on_time_ms must be less than period_ms");
        return false;
    }

    uint16_t targets[SS928_MAX_TARGET_NODES];
    uint8_t target_count = cmd->target_node_count;
    if (target_count > SS928_MAX_TARGET_NODES) {
        target_count = SS928_MAX_TARGET_NODES;
    }
    memcpy(targets, cmd->target_node_ids, target_count * sizeof(uint16_t));
    uint32_t task_hash = ss928_protocol_task_hash(cmd->task_id);

    seq_lock();
    snprintf(g_task_id, sizeof(g_task_id), "%s", cmd->task_id);
    g_task_hash = task_hash;
    g_led_period_ms = period_ms;
    g_led_on_ms = on_time_ms;
    g_duration_ms = duration_ms;
    g_target_node_count = target_count;
    memcpy(g_target_node_ids, targets, target_count * sizeof(uint16_t));
    seq_unlock();

    osal_printk("[MEASURE_SEQ] START: task=%s hash=0x%08lx period=%lu on=%u dur=%lu nodes=%u\r\n",
                cmd->task_id, (unsigned long)task_hash,
                (unsigned long)period_ms, on_time_ms,
                (unsigned long)duration_ms, target_count);

    bool any_sent = false;
    bool all_sent = true;
    for (uint8_t i = 0; i < target_count; i++) {
        uint16_t node_id = targets[i];
        uint32_t cmd_seq_out = 0;
        uint32_t actual_seq = 0;
        bool ok = false;
        bool is_broadcast = (node_id == SLE_TARGET_BROADCAST);

        if (is_broadcast) {
            led_sequence_cmd_packet_t pkt;
            seq_lock();
            actual_seq = ++g_cmd_seq;
            seq_unlock();
            sle_packet_build_led_sequence_cmd(&pkt, actual_seq, task_hash,
                                              node_id, LED_SEQ_CMD_START,
                                              period_ms, on_time_ms,
                                              duration_ms, start_delay_ms,
                                              (uint8_t)cmd->extraction_mode);
            ok = sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));
        } else {
            ok = sle_remote_send_sequence_start(node_id, task_hash,
                                                period_ms, on_time_ms,
                                                duration_ms, start_delay_ms,
                                                (uint8_t)cmd->extraction_mode,
                                                &cmd_seq_out);
            actual_seq = cmd_seq_out;
        }

        any_sent |= ok;
        if (!ok) all_sent = false;

        if (ok) {
            ss928_uart_send_sequence_event(cmd->task_id,
                is_broadcast ? "led_seq_start_broadcast_sent" : "led_seq_start_sent",
                node_id, actual_seq, true, 2);
        }
    }

    if (!any_sent) {
        seq_lock();
        g_sequence_running = false;
        seq_unlock();
        ss928_uart_send_error(cmd->task_id, "REMOTE_NODE_OFFLINE",
                              "Could not send LED_SEQ_START via SLE");
        return false;
    }

    if (!all_sent) {
        ss928_uart_send_sequence_event(cmd->task_id, "led_seq_start_partial_sent",
                                       0, 0, false, 2);
    }

    seq_lock();
    g_sequence_start_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);
    g_sequence_running = true;
    seq_unlock();
    return true;
}

bool measure_sequence_stop(const char *task_id, const char *reason)
{
    char active_task[SS928_TASK_ID_MAX_LEN];
    uint16_t targets[SS928_MAX_TARGET_NODES];
    uint8_t target_count = 0;
    uint32_t task_hash = 0;

    seq_lock();
    snprintf(active_task, sizeof(active_task), "%s",
             (task_id != NULL && task_id[0] != '\0') ? task_id : g_task_id);
    target_count = g_target_node_count;
    memcpy(targets, g_target_node_ids, target_count * sizeof(uint16_t));
    task_hash = g_task_hash;

    g_sequence_running = false;
    memset(g_task_id, 0, sizeof(g_task_id));
    g_task_hash = 0;
    g_target_node_count = 0;
    seq_unlock();

    osal_printk("[MEASURE_SEQ] STOP: task=%s reason=%s\r\n",
                active_task, reason ? reason : "");

    for (uint8_t i = 0; i < target_count; i++) {
        uint16_t node_id = targets[i];
        uint32_t cmd_seq_out = 0;
        uint32_t actual_seq = 0;
        bool ok = false;

        if (node_id == SLE_TARGET_BROADCAST) {
            led_sequence_cmd_packet_t pkt;
            seq_lock();
            actual_seq = ++g_cmd_seq;
            seq_unlock();
            sle_packet_build_led_sequence_cmd(&pkt, actual_seq, task_hash,
                                              node_id, LED_SEQ_CMD_STOP,
                                              0, 0, 0, 0, 0);
            ok = sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));
        } else {
            ok = sle_remote_send_sequence_stop(node_id, task_hash, &cmd_seq_out);
            actual_seq = cmd_seq_out;
        }

        ss928_uart_send_sequence_event(active_task,
            ok ? "led_seq_stop_sent" : "led_seq_stop_send_failed",
            node_id, actual_seq, ok, 0);
    }

    (void)ss928_uart_send_status_report();
    return true;
}

bool measure_sequence_emergency_off(void)
{
    osal_printk("[MEASURE_SEQ] EMERGENCY OFF!\r\n");

    uint32_t seq_num = 0;
    seq_lock();
    seq_num = ++g_cmd_seq;
    g_sequence_running = false;
    memset(g_task_id, 0, sizeof(g_task_id));
    g_task_hash = 0;
    g_target_node_count = 0;
    seq_unlock();

    led_sequence_cmd_packet_t pkt;
    sle_packet_build_led_sequence_cmd(&pkt, seq_num, 0,
                                      SLE_TARGET_BROADCAST, LED_SEQ_CMD_OFF,
                                      0, 0, 0, 0, 0);
    (void)sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));
    ss928_uart_send_error("", "emergency_off", "Emergency off executed");
    return true;
}

bool measure_sequence_is_running(void)
{
    seq_lock();
    bool running = g_sequence_running;
    seq_unlock();
    return running;
}

const char *measure_sequence_get_task_id(void)
{
    return g_task_id;
}

void measure_sequence_copy_task_id(char *out_buf, size_t max_len)
{
    if (out_buf == NULL || max_len == 0) return;
    seq_lock();
    snprintf(out_buf, max_len, "%s", g_task_id);
    seq_unlock();
}

bool measure_sequence_check_timeout(void)
{
    char expired_task[SS928_TASK_ID_MAX_LEN];
    uint16_t targets[SS928_MAX_TARGET_NODES];
    uint8_t target_count = 0;
    uint32_t task_hash = 0;

    uint32_t now_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);

    seq_lock();
    if (!g_sequence_running || g_duration_ms == 0) {
        seq_unlock();
        return false;
    }
    uint32_t elapsed = now_ms - g_sequence_start_ms;
    if (elapsed < (g_duration_ms + 1000U)) {
        seq_unlock();
        return false;
    }

    snprintf(expired_task, sizeof(expired_task), "%s", g_task_id);
    target_count = g_target_node_count;
    memcpy(targets, g_target_node_ids, target_count * sizeof(uint16_t));
    task_hash = g_task_hash;

    g_sequence_running = false;
    memset(g_task_id, 0, sizeof(g_task_id));
    g_task_hash = 0;
    g_target_node_count = 0;
    seq_unlock();

    osal_printk("[MEASURE_SEQ] Sequence duration expired (elapsed=%lums). Auto-stop.\r\n",
                (unsigned long)elapsed);

    for (uint8_t i = 0; i < target_count; i++) {
        uint16_t node_id = targets[i];
        if (node_id == SLE_TARGET_BROADCAST) {
            led_sequence_cmd_packet_t pkt;
            seq_lock();
            uint32_t seq_num = ++g_cmd_seq;
            seq_unlock();
            sle_packet_build_led_sequence_cmd(&pkt, seq_num, task_hash,
                                              node_id, LED_SEQ_CMD_STOP,
                                              0, 0, 0, 0, 0);
            (void)sle_remote_broadcast_packet((const uint8_t *)&pkt, sizeof(pkt));
        } else {
            (void)sle_remote_send_sequence_stop(node_id, task_hash, NULL);
        }
    }

    ss928_uart_send_sequence_event(expired_task, "duration_timeout", 0, 0, false, 0);
    (void)ss928_uart_send_status_report();
    return true;
}
