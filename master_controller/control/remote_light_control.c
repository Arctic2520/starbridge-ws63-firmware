/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Remote light control - allocates cmd_seq, builds SLE command packets,
 *              sends via SLE remote_cmd, and updates sensor_manager state.
 */

#include <string.h>
#include "remote_light_control.h"
#include "control_command.h"
#include "../sle/sle_packet.h"
#include "../sle/sle_remote_cmd.h"
#include "../drivers/sensor_manager.h"
#include "soc_osal.h"

/* ============================================================================
 * Static State
 * ============================================================================ */
static uint32_t g_cmd_seq = 0;

/* ============================================================================
 * Public API
 * ============================================================================ */

bool remote_light_control_send(const user_trigger_cmd_t *user_cmd,
                               uint32_t *cmd_seq_out)
{
    char err[64];

    if (!control_command_validate(user_cmd, err, sizeof(err))) {
        sensor_manager_set_fault(FAULT_REMOTE_CMD_INVALID);
        osal_printk("[REMOTE_LIGHT] Invalid command: %s\r\n", err);
        return false;
    }

    uint32_t cmd_seq = ++g_cmd_seq;

    /* Build the remote light command packet */
    remote_light_cmd_packet_t pkt;
    sle_packet_build_remote_light_cmd(&pkt,
                                      cmd_seq,
                                      user_cmd->target_node_id,
                                      user_cmd->mode,
                                      user_cmd->freq_hz,
                                      user_cmd->on_time_ms,
                                      user_cmd->duration_ms,
                                      user_cmd->start_delay_ms,
                                      user_cmd->repeat_count,
                                      user_cmd->duty_percent);

    /* Send via SLE */
    bool ok = sle_remote_send_light_cmd(&pkt);
    if (ok) {
        sensor_manager_update_last_cmd(cmd_seq, user_cmd->mode);
        if (cmd_seq_out) {
            *cmd_seq_out = cmd_seq;
        }
        osal_printk("[REMOTE_LIGHT] Sent cmd_seq=%u target=%u mode=%u freq=%u on=%u dur=%lu\r\n",
                    (unsigned int)cmd_seq,
                    user_cmd->target_node_id,
                    user_cmd->mode,
                    user_cmd->freq_hz,
                    user_cmd->on_time_ms,
                    (unsigned long)user_cmd->duration_ms);
    } else {
        osal_printk("[REMOTE_LIGHT] Send failed cmd_seq=%u\r\n", (unsigned int)cmd_seq);
    }

    return ok;
}

bool remote_light_control_off(uint16_t target_node_id)
{
    user_trigger_cmd_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.target_node_id = target_node_id;
    cmd.mode = REMOTE_LIGHT_MODE_OFF;

    return remote_light_control_send(&cmd, NULL);
}
