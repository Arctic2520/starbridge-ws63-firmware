/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Control command parser and validator powered by json_lite.
 */

#include <string.h>
#include <stdio.h>
#include "control_command.h"
#include "json_lite.h"

#ifndef STARBRIDGE_HOST_TEST
#include "remote_light_control.h"
#include "sensor_manager.h"
#include "soc_osal.h"
#endif

#ifndef CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ
#define CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ     100
#endif
#ifndef CONFIG_REMOTE_LIGHT_MAX_DURATION_MS
#define CONFIG_REMOTE_LIGHT_MAX_DURATION_MS 600000
#endif

bool control_command_validate(const user_trigger_cmd_t *cmd, char *err, uint32_t err_len)
{
    if (cmd == NULL) {
        if (err != NULL && err_len > 0) snprintf(err, err_len, "command is NULL");
        return false;
    }
    if (cmd->target_node_id == 0) {
        if (err != NULL && err_len > 0) snprintf(err, err_len, "target_node_id invalid");
        return false;
    }
    if (cmd->mode > REMOTE_LIGHT_MODE_BURST) {
        if (err != NULL && err_len > 0) snprintf(err, err_len, "mode invalid (0-3)");
        return false;
    }
    if (cmd->mode == REMOTE_LIGHT_MODE_OFF) {
        return true;
    }
    if (cmd->mode == REMOTE_LIGHT_MODE_ON) {
        if (cmd->duration_ms > CONFIG_REMOTE_LIGHT_MAX_DURATION_MS) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "duration_ms too large (max %d)",
                         CONFIG_REMOTE_LIGHT_MAX_DURATION_MS);
            }
            return false;
        }
        return true;
    }

    if (cmd->mode == REMOTE_LIGHT_MODE_BLINK || cmd->mode == REMOTE_LIGHT_MODE_BURST) {
        if (cmd->freq_hz < 1 || cmd->freq_hz > CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "freq_hz out of range (1-%d)",
                         CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ);
            }
            return false;
        }
        if (cmd->on_time_ms < 1 || cmd->on_time_ms > 1000) {
            if (err != NULL && err_len > 0) snprintf(err, err_len, "on_time_ms out of range (1-1000)");
            return false;
        }
        if (cmd->duty_percent > 0 && (cmd->duty_percent < 1 || cmd->duty_percent > 99)) {
            if (err != NULL && err_len > 0) snprintf(err, err_len, "duty_percent out of range (1-99)");
            return false;
        }
        uint32_t period_ms = 1000U / cmd->freq_hz;
        if (period_ms == 0 || cmd->on_time_ms > period_ms) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "on_time_ms (%u) exceeds period_ms (%lu)",
                         cmd->on_time_ms, (unsigned long)period_ms);
            }
            return false;
        }
        if (cmd->duration_ms > CONFIG_REMOTE_LIGHT_MAX_DURATION_MS) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "duration_ms too large (max %d)",
                         CONFIG_REMOTE_LIGHT_MAX_DURATION_MS);
            }
            return false;
        }
    }

    if (cmd->start_delay_ms > 10000) {
        if (err != NULL && err_len > 0) snprintf(err, err_len, "start_delay_ms too large (max 10000)");
        return false;
    }
    return true;
}

bool control_command_parse_json(const char *json_str, user_trigger_cmd_t *cmd_out)
{
    if (json_str == NULL || cmd_out == NULL) return false;
    memset(cmd_out, 0, sizeof(*cmd_out));

    char mode_str[16] = { 0 };
    if (!json_lite_get_string(json_str, "mode", mode_str, sizeof(mode_str))) {
        return false;
    }
    if (strcmp(mode_str, "off") == 0)        cmd_out->mode = REMOTE_LIGHT_MODE_OFF;
    else if (strcmp(mode_str, "on") == 0)    cmd_out->mode = REMOTE_LIGHT_MODE_ON;
    else if (strcmp(mode_str, "blink") == 0) cmd_out->mode = REMOTE_LIGHT_MODE_BLINK;
    else if (strcmp(mode_str, "burst") == 0) cmd_out->mode = REMOTE_LIGHT_MODE_BURST;
    else return false;

    int32_t val = 0;
    if (!json_lite_get_int(json_str, "target_node_id", &val) || val <= 0 || val > 65535) {
        return false;
    }
    cmd_out->target_node_id = (uint16_t)val;

    if (json_lite_get_int(json_str, "freq_hz", &val)) {
        if (val < 0 || val > 1000) return false;
        cmd_out->freq_hz = (uint16_t)val;
    }
    if (json_lite_get_int(json_str, "on_time_ms", &val)) {
        if (val < 0 || val > 1000) return false;
        cmd_out->on_time_ms = (uint16_t)val;
    }
    if (json_lite_get_int(json_str, "duration_ms", &val)) {
        if (val < 0) return false;
        cmd_out->duration_ms = (uint32_t)val;
    }
    if (json_lite_get_int(json_str, "start_delay_ms", &val)) {
        if (val < 0 || val > 10000) return false;
        cmd_out->start_delay_ms = (uint16_t)val;
    }
    if (json_lite_get_int(json_str, "repeat_count", &val)) {
        if (val < 0 || val > 65535) return false;
        cmd_out->repeat_count = (uint16_t)val;
    }
    if (json_lite_get_int(json_str, "duty_percent", &val)) {
        if (val < 0 || val > 100) return false;
        cmd_out->duty_percent = (uint8_t)val;
    }

    return true;
}

#ifndef STARBRIDGE_HOST_TEST
bool control_command_handle_trigger(const user_trigger_cmd_t *cmd, uint32_t *cmd_seq_out)
{
    char err[64];
    if (!control_command_validate(cmd, err, sizeof(err))) {
        sensor_manager_set_fault(FAULT_REMOTE_CMD_INVALID);
        osal_printk("[CONTROL] Invalid command: %s\r\n", err);
        return false;
    }
    return remote_light_control_send(cmd, cmd_seq_out);
}
#endif
