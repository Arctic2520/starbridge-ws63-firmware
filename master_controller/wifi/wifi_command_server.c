/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: WiFi HTTP JSON trigger command dispatcher.
 */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "soc_osal.h"
#include "common_def.h"
#include "wifi_command_server.h"
#include "wifi_data_server.h"
#include "wifi_main_controller.h"
#include "../control/control_command.h"
#include "sensor_manager.h"
#include "json_lite.h"

bool wifi_command_process_json(const char *json_str, char *rsp_buf, uint32_t rsp_len)
{
    if (json_str == NULL) {
        return false;
    }

    user_trigger_cmd_t cmd;
    if (!control_command_parse_json(json_str, &cmd)) {
        osal_printk("[WIFI_CMD] JSON parse failed.\r\n");
        if (rsp_buf != NULL && rsp_len > 0) {
            wifi_data_build_response_json(rsp_buf, rsp_len, false, 0, NULL, "json parse error");
        }
        return false;
    }

    uint32_t cmd_seq = 0;
    bool ok = control_command_handle_trigger(&cmd, &cmd_seq);

    if (rsp_buf != NULL && rsp_len > 0) {
        if (ok) {
            wifi_data_build_response_json(rsp_buf, rsp_len, true, cmd_seq, "sent by SLE", NULL);
        } else {
            wifi_data_build_response_json(rsp_buf, rsp_len, false, cmd_seq, NULL, "send failed");
        }
    }
    return ok;
}

bool wifi_command_process_raw(const char *cmd_str, char *rsp_buf, uint32_t rsp_len)
{
    unused(cmd_str);
    if (rsp_buf != NULL && rsp_len > 0) {
        wifi_data_build_response_json(rsp_buf, rsp_len, false, 0, NULL,
                                      "raw command disabled, use JSON API");
    }
    return false;
}

bool wifi_command_process_off(const char *json_str, char *rsp_buf, uint32_t rsp_len)
{
    uint16_t target_node_id = 1;
    if (json_str != NULL && json_str[0] != '\0') {
        int32_t target = 0;
        if (json_lite_get_int(json_str, "target_node_id", &target) &&
            target > 0 && target <= 0xFFFF) {
            target_node_id = (uint16_t)target;
        }
    }

    user_trigger_cmd_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.target_node_id = target_node_id;
    cmd.mode = REMOTE_LIGHT_MODE_OFF;

    uint32_t cmd_seq = 0;
    bool ok = control_command_handle_trigger(&cmd, &cmd_seq);

    if (rsp_buf != NULL && rsp_len > 0) {
        if (ok) {
            wifi_data_build_response_json(rsp_buf, rsp_len, true, cmd_seq, "light off sent", NULL);
        } else {
            wifi_data_build_response_json(rsp_buf, rsp_len, false, cmd_seq, NULL, "send off failed");
        }
    }
    return ok;
}
