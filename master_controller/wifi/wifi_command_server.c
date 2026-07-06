/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi command server task.
 *              Listens for trigger commands via TCP and dispatches them.
 *
 * NOTE: The network I/O in wifi_command_server_task() uses placeholder APIs.
 *       Replace with actual SDK TCP/HTTP server APIs after consulting SDK sample.
 *       The command parsing and dispatching functions are complete.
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
#include "../drivers/sensor_manager.h"

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_WIFI_DATA_SERVER_PORT
#define CONFIG_WIFI_DATA_SERVER_PORT    8080
#endif

/* ============================================================================
 * Command Processing
 * ============================================================================ */

bool wifi_command_process_json(const char *json_str, char *rsp_buf, uint32_t rsp_len)
{
    if (json_str == NULL) {
        return false;
    }

    user_trigger_cmd_t cmd;
    if (!control_command_parse_json(json_str, &cmd)) {
        osal_printk("[WIFI_CMD] JSON parse failed: %s\r\n", json_str);
        if (rsp_buf != NULL && rsp_len > 0) {
            wifi_data_build_response_json(rsp_buf, rsp_len, false, 0, NULL, "json parse error");
        }
        return false;
    }

    osal_printk("[WIFI_CMD] Trigger command received: mode=%u target=%u\r\n",
                cmd.mode, cmd.target_node_id);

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

/*
 * Deprecated: raw command disabled for safety.
 * Use JSON API (POST /api/trigger) instead.
 * Raw atoi-to-uint16_t is unsafe against negative/overflow input.
 */
bool wifi_command_process_raw(const char *cmd_str, char *rsp_buf, uint32_t rsp_len)
{
    unused(cmd_str);

    if (rsp_buf != NULL && rsp_len > 0) {
        wifi_data_build_response_json(rsp_buf, rsp_len, false, 0, NULL,
                                      "raw command disabled, use JSON API");
    }

    return false;
}

/* ============================================================================
 * Light Off Command
 * ============================================================================ */

/* Simple helper: find integer value for a JSON key */
static bool cmd_json_get_int(const char *json, const char *key, int *value)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *pos = strstr(json, search);
    if (pos == NULL) return false;
    pos = strchr(pos + strlen(search), ':');
    if (pos == NULL) return false;
    pos++;
    while (*pos == ' ' || *pos == '\t') pos++;
    *value = 0;
    bool negative = false;
    if (*pos == '-') { negative = true; pos++; }
    while (*pos >= '0' && *pos <= '9') {
        *value = *value * 10 + (*pos - '0');
        pos++;
    }
    if (negative) *value = -*value;
    return true;
}

bool wifi_command_process_off(const char *json_str, char *rsp_buf, uint32_t rsp_len)
{
    uint16_t target_node_id = 1;

    /* Try to parse target_node_id from JSON body */
    if (json_str != NULL && strlen(json_str) > 0) {
        int target = 0;
        if (cmd_json_get_int(json_str, "target_node_id", &target)) {
            if (target > 0 && target <= 0xFFFF) {
                target_node_id = (uint16_t)target;
            }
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

/*
 * Deprecated:
 * Do not create this task. Unified wifi_http_server_task in
 * wifi/wifi_http_server.c handles all HTTP routes including POST /api/trigger.
 * wifi_command_server.c is retained only as command parser/handler library.
 */
void *wifi_command_server_task(const char *arg)
{
    unused(arg);
    osal_printk("[WIFI_CMD] Deprecated task - use WifiHttpTask instead.\r\n");
    while (1) {
        osal_msleep(60000);
    }
    return NULL;
}
