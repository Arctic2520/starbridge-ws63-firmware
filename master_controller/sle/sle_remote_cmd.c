/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE connected 1-to-1 remote light command sender.
 *              Sends light control commands via SSAP notify to the single
 *              connected remote StarFlash node.
 */

#include <string.h>
#include "sle_remote_cmd.h"
#include "sle_packet.h"
#include "sle_main_controller.h"
#include "../drivers/sensor_manager.h"
#include "soc_osal.h"

/* ============================================================================
 * Static State
 * ============================================================================ */
static bool g_sle_remote_cmd_initialized = false;

/* ============================================================================
 * Public API
 * ============================================================================ */

bool sle_remote_cmd_init(void)
{
    g_sle_remote_cmd_initialized = true;
    osal_printk("[SLE_REMOTE_CMD] Initialized (connected 1-to-1 mode).\r\n");
    return true;
}

bool sle_remote_send_light_cmd(const remote_light_cmd_packet_t *cmd)
{
    if (cmd == NULL) {
        return false;
    }

    if (!g_sle_remote_cmd_initialized) {
        osal_printk("[SLE_REMOTE_CMD] Not initialized.\r\n");
        return false;
    }

    if (!sle_is_remote_connected()) {
        osal_printk("[SLE_REMOTE_CMD] No remote node connected.\r\n");
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        return false;
    }

    osal_printk("[SLE_REMOTE_CMD] Sending: seq=%lu target=%u mode=%u freq=%u on=%u dur=%lu\r\n",
                (unsigned long)cmd->cmd_seq,
                cmd->target_node_id,
                cmd->mode,
                cmd->freq_hz,
                cmd->on_time_ms,
                (unsigned long)cmd->duration_ms);

    bool ok = sle_send_packet((const uint8_t *)cmd, sizeof(remote_light_cmd_packet_t));
    if (!ok) {
        osal_printk("[SLE_REMOTE_CMD] Send failed seq=%lu\r\n",
                    (unsigned long)cmd->cmd_seq);
        return false;
    }

    osal_printk("[SLE_REMOTE_CMD] Sent OK seq=%lu\r\n", (unsigned long)cmd->cmd_seq);
    return true;
}

bool sle_remote_send_light_blink(uint16_t target_node_id,
                                 uint16_t freq_hz,
                                 uint16_t on_time_ms,
                                 uint32_t duration_ms,
                                 uint16_t start_delay_ms)
{
    remote_light_cmd_packet_t pkt;
    static uint32_t auto_seq = 0;

    sle_packet_build_remote_light_cmd(&pkt,
                                      ++auto_seq,
                                      target_node_id,
                                      REMOTE_LIGHT_MODE_BLINK,
                                      freq_hz,
                                      on_time_ms,
                                      duration_ms,
                                      start_delay_ms,
                                      0,
                                      50);

    return sle_remote_send_light_cmd(&pkt);
}

bool sle_remote_send_light_off(uint16_t target_node_id)
{
    remote_light_cmd_packet_t pkt;
    static uint32_t auto_seq = 0;

    sle_packet_build_remote_light_cmd(&pkt,
                                      ++auto_seq,
                                      target_node_id,
                                      REMOTE_LIGHT_MODE_OFF,
                                      0, 0, 0, 0, 0, 0);

    return sle_remote_send_light_cmd(&pkt);
}

/* ============================================================================
 * Sequence Command Senders
 * ============================================================================ */

static uint32_t g_seq_cmd_auto_seq = 1000; /* Separate counter from old light cmds */

bool sle_remote_send_sequence_start(uint16_t target_node_id,
                                    uint32_t task_hash,
                                    uint32_t period_ms,
                                    uint16_t on_time_ms,
                                    uint32_t duration_ms,
                                    uint16_t start_delay_ms,
                                    uint8_t extraction_mode,
                                    uint32_t *cmd_seq_out)
{
    if (!g_sle_remote_cmd_initialized) {
        osal_printk("[SLE_REMOTE_CMD] Not initialized.\r\n");
        return false;
    }

    if (!sle_is_remote_connected()) {
        osal_printk("[SLE_REMOTE_CMD] No remote node connected.\r\n");
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        return false;
    }

    led_sequence_cmd_packet_t pkt;
    uint32_t cmd_seq = ++g_seq_cmd_auto_seq;

    sle_packet_build_led_sequence_cmd(&pkt, cmd_seq, task_hash,
                                      target_node_id, LED_SEQ_CMD_START,
                                      period_ms, on_time_ms, duration_ms,
                                      start_delay_ms, extraction_mode);

    osal_printk("[SLE_REMOTE_CMD] Seq START: seq=%lu target=%u period=%lu on=%u dur=%lu\r\n",
                (unsigned long)cmd_seq, target_node_id,
                (unsigned long)period_ms, on_time_ms, (unsigned long)duration_ms);

    bool ok = sle_send_packet((const uint8_t *)&pkt, sizeof(pkt));
    if (ok && cmd_seq_out) {
        *cmd_seq_out = cmd_seq;
    }
    return ok;
}

bool sle_remote_send_sequence_stop(uint16_t target_node_id,
                                   uint32_t task_hash,
                                   uint32_t *cmd_seq_out)
{
    if (!g_sle_remote_cmd_initialized) {
        osal_printk("[SLE_REMOTE_CMD] Not initialized.\r\n");
        return false;
    }

    if (!sle_is_remote_connected()) {
        osal_printk("[SLE_REMOTE_CMD] No remote node connected.\r\n");
        return false;
    }

    led_sequence_cmd_packet_t pkt;
    uint32_t cmd_seq = ++g_seq_cmd_auto_seq;

    sle_packet_build_led_sequence_cmd(&pkt, cmd_seq, task_hash,
                                      target_node_id, LED_SEQ_CMD_STOP,
                                      0, 0, 0, 0, 0);

    osal_printk("[SLE_REMOTE_CMD] Seq STOP: seq=%lu target=%u\r\n",
                (unsigned long)cmd_seq, target_node_id);

    bool ok = sle_send_packet((const uint8_t *)&pkt, sizeof(pkt));
    if (ok && cmd_seq_out) {
        *cmd_seq_out = cmd_seq;
    }
    return ok;
}

bool sle_remote_broadcast_packet(const uint8_t *pkt, uint16_t len)
{
    if (pkt == NULL || len == 0) return false;

    /* In single-connection mode, broadcast = send to the one connected node.
     * When multi-node is enabled, iterate all conn_id[] entries. */
    return sle_send_packet(pkt, len);
}
