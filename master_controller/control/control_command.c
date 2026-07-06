/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Control command parser and validator.
 *              Validates user trigger commands and dispatches to remote_light_control.
 */

#include <string.h>
#include <stdio.h>
#include "control_command.h"
#include "remote_light_control.h"
#include "../drivers/sensor_manager.h"
#include "../sle/sle_packet.h"
#include "soc_osal.h"

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ
#define CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ   100
#endif
#ifndef CONFIG_REMOTE_LIGHT_MAX_DURATION_MS
#define CONFIG_REMOTE_LIGHT_MAX_DURATION_MS 600000
#endif

/* ============================================================================
 * Command Validation
 * ============================================================================ */

bool control_command_validate(const user_trigger_cmd_t *cmd, char *err, uint32_t err_len)
{
    if (cmd == NULL) {
        if (err != NULL && err_len > 0) {
            snprintf(err, err_len, "command is NULL");
        }
        return false;
    }

    if (cmd->target_node_id == 0) {
        if (err != NULL && err_len > 0) {
            snprintf(err, err_len, "target_node_id invalid");
        }
        return false;
    }

    if (cmd->mode > REMOTE_LIGHT_MODE_BURST) {
        if (err != NULL && err_len > 0) {
            snprintf(err, err_len, "mode invalid (0-3)");
        }
        return false;
    }

    /* OFF mode: only target_node_id matters, other params ignored */
    if (cmd->mode == REMOTE_LIGHT_MODE_OFF) {
        return true;
    }

    /* ON mode: only need duration_ms check (0 = stay on until OFF) */
    if (cmd->mode == REMOTE_LIGHT_MODE_ON) {
        if (cmd->duration_ms > CONFIG_REMOTE_LIGHT_MAX_DURATION_MS) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "duration_ms too large (max %d)", CONFIG_REMOTE_LIGHT_MAX_DURATION_MS);
            }
            return false;
        }
        return true;
    }

    /* BLINK / BURST modes: full parameter validation */
    if (cmd->mode == REMOTE_LIGHT_MODE_BLINK || cmd->mode == REMOTE_LIGHT_MODE_BURST) {
        if (cmd->freq_hz < 1 || cmd->freq_hz > CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "freq_hz out of range (1-%d)", CONFIG_REMOTE_LIGHT_MAX_FREQ_HZ);
            }
            return false;
        }

        if (cmd->on_time_ms < 1 || cmd->on_time_ms > 1000) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "on_time_ms out of range (1-1000)");
            }
            return false;
        }

        if (cmd->duty_percent > 0 && (cmd->duty_percent < 1 || cmd->duty_percent > 99)) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "duty_percent out of range (1-99)");
            }
            return false;
        }

        /* Check on_time_ms does not exceed period */
        uint32_t period_ms = 1000U / cmd->freq_hz;
        if (period_ms == 0) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "freq_hz too high, period_ms is zero");
            }
            return false;
        }
        if (cmd->on_time_ms > period_ms) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "on_time_ms (%u) exceeds period_ms (%lu)",
                        cmd->on_time_ms, (unsigned long)period_ms);
            }
            return false;
        }

        if (cmd->duration_ms > CONFIG_REMOTE_LIGHT_MAX_DURATION_MS) {
            if (err != NULL && err_len > 0) {
                snprintf(err, err_len, "duration_ms too large (max %d)", CONFIG_REMOTE_LIGHT_MAX_DURATION_MS);
            }
            return false;
        }
    }

    if (cmd->start_delay_ms > 10000) {
        if (err != NULL && err_len > 0) {
            snprintf(err, err_len, "start_delay_ms too large (max 10000)");
        }
        return false;
    }

    return true;
}

/* ============================================================================
 * Command Handling
 * ============================================================================ */

bool control_command_handle_trigger(const user_trigger_cmd_t *cmd, uint32_t *cmd_seq_out)
{
    char err[64];

    if (!control_command_validate(cmd, err, sizeof(err))) {
        sensor_manager_set_fault(FAULT_REMOTE_CMD_INVALID);
        osal_printk("[CONTROL] Invalid command: %s\r\n", err);
        return false;
    }

    osal_printk("[CONTROL] Trigger: target=%u mode=%u freq=%u on=%u duration=%lu delay=%u\r\n",
                cmd->target_node_id, cmd->mode, cmd->freq_hz,
                cmd->on_time_ms, (unsigned long)cmd->duration_ms, cmd->start_delay_ms);

    return remote_light_control_send(cmd, cmd_seq_out);
}

/* ============================================================================
 * JSON Parsing (simple manual parser for embedded use)
 * ============================================================================ */

/* Helper: find integer value for a JSON key in a simple flat JSON object */
static bool json_get_int(const char *json, const char *key, int *value)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *pos = strstr(json, search);
    if (pos == NULL) return false;

    /* Skip past key and colon */
    pos = strchr(pos + strlen(search), ':');
    if (pos == NULL) return false;
    pos++;

    /* Skip whitespace */
    while (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r') pos++;

    /* Parse integer */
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

/* Helper: find string value for a JSON key */
static bool json_get_string(const char *json, const char *key, char *value, uint32_t max_len)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *pos = strstr(json, search);
    if (pos == NULL) return false;

    /* Skip past key and colon */
    pos = strchr(pos + strlen(search), ':');
    if (pos == NULL) return false;
    pos++;

    /* Skip whitespace */
    while (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r') pos++;

    /* Expect opening quote */
    if (*pos != '"') return false;
    pos++;

    /* Copy string until closing quote */
    uint32_t i = 0;
    while (*pos != '"' && *pos != '\0' && i < max_len - 1) {
        value[i++] = *pos++;
    }
    value[i] = '\0';
    return true;
}

bool control_command_parse_json(const char *json_str, user_trigger_cmd_t *cmd_out)
{
    if (json_str == NULL || cmd_out == NULL) return false;

    memset(cmd_out, 0, sizeof(*cmd_out));

    /* Parse mode as string */
    char mode_str[16] = {0};
    if (json_get_string(json_str, "mode", mode_str, sizeof(mode_str))) {
        if (strcmp(mode_str, "off") == 0) {
            cmd_out->mode = REMOTE_LIGHT_MODE_OFF;
        } else if (strcmp(mode_str, "on") == 0) {
            cmd_out->mode = REMOTE_LIGHT_MODE_ON;
        } else if (strcmp(mode_str, "blink") == 0) {
            cmd_out->mode = REMOTE_LIGHT_MODE_BLINK;
        } else if (strcmp(mode_str, "burst") == 0) {
            cmd_out->mode = REMOTE_LIGHT_MODE_BURST;
        } else {
            return false;
        }
    } else {
        return false;
    }

    /* Parse integer fields with range protection */
    int val;

    /* target_node_id: must be positive */
    if (json_get_int(json_str, "target_node_id", &val)) {
        if (val <= 0 || val > 65535) {
            return false;
        }
        cmd_out->target_node_id = (uint16_t)val;
    } else {
        return false;
    }

    /* freq_hz: 0-1000, negative rejected */
    if (json_get_int(json_str, "freq_hz", &val)) {
        if (val < 0 || val > 1000) {
            return false;
        }
        cmd_out->freq_hz = (uint16_t)val;
    }

    /* on_time_ms: 0-1000, negative rejected */
    if (json_get_int(json_str, "on_time_ms", &val)) {
        if (val < 0 || val > 1000) {
            return false;
        }
        cmd_out->on_time_ms = (uint16_t)val;
    }

    /* duration_ms: must not be negative */
    if (json_get_int(json_str, "duration_ms", &val)) {
        if (val < 0) {
            return false;
        }
        cmd_out->duration_ms = (uint32_t)val;
    }

    /* start_delay_ms: 0-10000, negative rejected */
    if (json_get_int(json_str, "start_delay_ms", &val)) {
        if (val < 0 || val > 10000) {
            return false;
        }
        cmd_out->start_delay_ms = (uint16_t)val;
    }

    /* repeat_count: 0-65535, negative rejected */
    if (json_get_int(json_str, "repeat_count", &val)) {
        if (val < 0 || val > 65535) {
            return false;
        }
        cmd_out->repeat_count = (uint16_t)val;
    }

    /* duty_percent: 0-100, negative rejected */
    if (json_get_int(json_str, "duty_percent", &val)) {
        if (val < 0 || val > 100) {
            return false;
        }
        cmd_out->duty_percent = (uint8_t)val;
    }

    return true;
}
