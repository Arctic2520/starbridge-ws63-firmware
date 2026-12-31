/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SLE connected 1-to-1 remote light command sender.
 *              Honors CONFIG_SLE_CMD_REPEAT_COUNT and CONFIG_SLE_CMD_REPEAT_INTERVAL_MS.
 */

#include <string.h>
#include "sle_remote_cmd.h"
#include "sle_packet.h"
#include "sle_main_controller.h"
#include "sensor_manager.h"
#include "soc_osal.h"

#ifndef CONFIG_SLE_CMD_REPEAT_COUNT
#define CONFIG_SLE_CMD_REPEAT_COUNT       1
#endif
#ifndef CONFIG_SLE_CMD_REPEAT_INTERVAL_MS
#define CONFIG_SLE_CMD_REPEAT_INTERVAL_MS 30
#endif

static bool g_sle_remote_cmd_initialized = false;
static uint32_t g_seq_cmd_auto_seq = 1000;

static bool send_with_repeat(const uint8_t *buf, uint16_t len)
{
    int repeats = (CONFIG_SLE_CMD_REPEAT_COUNT > 0) ? CONFIG_SLE_CMD_REPEAT_COUNT : 1;
    bool any_ok = false;

    for (int i = 0; i < repeats; i++) {
        if (sle_send_packet(buf, len)) {
            any_ok = true;
        }
        if (i + 1 < repeats && CONFIG_SLE_CMD_REPEAT_INTERVAL_MS > 0) {
            osal_msleep(CONFIG_SLE_CMD_REPEAT_INTERVAL_MS);
        }
    }
    return any_ok;
}

bool sle_remote_cmd_init(void)
{
    g_sle_remote_cmd_initialized = true;
    osal_printk("[SLE_REMOTE_CMD] Initialized (repeat=%d).\r\n", (int)CONFIG_SLE_CMD_REPEAT_COUNT);
    return true;
}

bool sle_remote_send_light_cmd(const remote_light_cmd_packet_t *cmd)
{
    if (cmd == NULL || !g_sle_remote_cmd_initialized) {
        return false;
    }
    if (!sle_is_remote_connected()) {
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        return false;
    }
    return send_with_repeat((const uint8_t *)cmd, sizeof(remote_light_cmd_packet_t));
}

bool sle_remote_send_light_blink(uint16_t target_node_id,
                                 uint16_t freq_hz,
                                 uint16_t on_time_ms,
                                 uint32_t duration_ms,
                                 uint16_t start_delay_ms)
{
    remote_light_cmd_packet_t pkt;
    static uint32_t auto_seq = 0;
    uint32_t seq = __atomic_add_fetch(&auto_seq, 1U, __ATOMIC_RELAXED);

    sle_packet_build_remote_light_cmd(&pkt, seq, target_node_id,
                                      REMOTE_LIGHT_MODE_BLINK, freq_hz,
                                      on_time_ms, duration_ms, start_delay_ms, 0, 50);
    return sle_remote_send_light_cmd(&pkt);
}

bool sle_remote_send_light_off(uint16_t target_node_id)
{
    remote_light_cmd_packet_t pkt;
    static uint32_t auto_seq = 0;
    uint32_t seq = __atomic_add_fetch(&auto_seq, 1U, __ATOMIC_RELAXED);

    sle_packet_build_remote_light_cmd(&pkt, seq, target_node_id,
                                      REMOTE_LIGHT_MODE_OFF, 0, 0, 0, 0, 0, 0);
    return sle_remote_send_light_cmd(&pkt);
}

bool sle_remote_send_sequence_start(uint16_t target_node_id,
                                    uint32_t task_hash,
                                    uint32_t period_ms,
                                    uint16_t on_time_ms,
                                    uint32_t duration_ms,
                                    uint16_t start_delay_ms,
                                    uint8_t extraction_mode,
                                    uint32_t *cmd_seq_out)
{
    if (!g_sle_remote_cmd_initialized || !sle_is_remote_connected()) {
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        return false;
    }

    led_sequence_cmd_packet_t pkt;
    uint32_t cmd_seq = __atomic_add_fetch(&g_seq_cmd_auto_seq, 1U, __ATOMIC_RELAXED);

    sle_packet_build_led_sequence_cmd(&pkt, cmd_seq, task_hash,
                                      target_node_id, LED_SEQ_CMD_START,
                                      period_ms, on_time_ms, duration_ms,
                                      start_delay_ms, extraction_mode);

    bool ok = send_with_repeat((const uint8_t *)&pkt, sizeof(pkt));
    if (ok && cmd_seq_out != NULL) {
        *cmd_seq_out = cmd_seq;
    }
    return ok;
}

bool sle_remote_send_sequence_stop(uint16_t target_node_id,
                                   uint32_t task_hash,
                                   uint32_t *cmd_seq_out)
{
    if (!g_sle_remote_cmd_initialized || !sle_is_remote_connected()) {
        return false;
    }

    led_sequence_cmd_packet_t pkt;
    uint32_t cmd_seq = __atomic_add_fetch(&g_seq_cmd_auto_seq, 1U, __ATOMIC_RELAXED);

    sle_packet_build_led_sequence_cmd(&pkt, cmd_seq, task_hash,
                                      target_node_id, LED_SEQ_CMD_STOP,
                                      0, 0, 0, 0, 0);

    bool ok = send_with_repeat((const uint8_t *)&pkt, sizeof(pkt));
    if (ok && cmd_seq_out != NULL) {
        *cmd_seq_out = cmd_seq;
    }
    return ok;
}

bool sle_remote_broadcast_packet(const uint8_t *pkt, uint16_t len)
{
    if (pkt == NULL || len == 0) return false;
    return send_with_repeat(pkt, len);
}
