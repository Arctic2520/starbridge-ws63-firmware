/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Remote light control — allocates cmd_seq, builds SLE command packets,
 *              sends via SLE remote_cmd, and updates sensor_manager state.
 */

#include <string.h>
#include "remote_light_control.h"
#include "control_command.h"
#include "sle_packet.h"
#include "../sle/sle_remote_cmd.h"
#include "sensor_manager.h"
#include "soc_osal.h"

static uint32_t g_cmd_seq = 0;

bool remote_light_control_send(const user_trigger_cmd_t *user_cmd,
                               uint32_t *cmd_seq_out)
{
    char err[64];
    if (!control_command_validate(user_cmd, err, sizeof(err))) {
        sensor_manager_set_fault(FAULT_REMOTE_CMD_INVALID);
        osal_printk("[REMOTE_LIGHT] Invalid command: %s\r\n", err);
        return false;
    }

    uint32_t cmd_seq = __atomic_add_fetch(&g_cmd_seq, 1U, __ATOMIC_RELAXED);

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

    bool ok = sle_remote_send_light_cmd(&pkt);
    if (ok) {
        sensor_manager_update_last_cmd(cmd_seq, user_cmd->mode);
        if (cmd_seq_out != NULL) {
            *cmd_seq_out = cmd_seq;
        }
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
