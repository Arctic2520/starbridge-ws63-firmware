/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SS928 UART JSON Line protocol parser.
 *              Manual JSON parsing (no external library) — reuses the
 *              json_get_int / json_get_string pattern from control_command.c.
 */

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "soc_osal.h"
#include "ss928_protocol.h"
#include "../control/measure_sequence.h"
#include "../uart/ss928_uart.h"

/* ============================================================================
 * Manual JSON Helpers (same pattern as control_command.c)
 * ============================================================================ */

static bool json_get_int(const char *json, const char *key, int *value)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *pos = strstr(json, search);
    if (pos == NULL) return false;

    pos = strchr(pos + strlen(search), ':');
    if (pos == NULL) return false;
    pos++;

    while (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r') pos++;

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

static bool json_get_string(const char *json, const char *key, char *value, uint32_t max_len)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *pos = strstr(json, search);
    if (pos == NULL) return false;

    pos = strchr(pos + strlen(search), ':');
    if (pos == NULL) return false;
    pos++;

    while (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r') pos++;

    if (*pos != '"') return false;
    pos++;

    uint32_t i = 0;
    while (*pos != '"' && *pos != '\0' && i < max_len - 1) {
        value[i++] = *pos++;
    }
    value[i] = '\0';
    return true;
}

/* ============================================================================
 * Target Nodes Parsing
 * ============================================================================ */

static void parse_target_nodes(const char *json, uint16_t *ids_out, uint8_t *count_out)
{
    *count_out = 0;

    /* Look for "target_nodes" array */
    const char *key_pos = strstr(json, "\"target_nodes\"");
    if (key_pos == NULL) {
        /* First runnable version defaults to the single remote node. */
        ids_out[0] = 1;
        *count_out = 1;
        return;
    }

    /* Skip to opening bracket */
    const char *arr = strchr(key_pos, '[');
    if (arr == NULL) {
        ids_out[0] = 1;
        *count_out = 1;
        return;
    }
    arr++; /* skip '[' */

    while (*count_out < SS928_MAX_TARGET_NODES) {
        /* Skip whitespace and separators */
        while (*arr == ' ' || *arr == '\t' || *arr == '\n' || *arr == '\r' || *arr == ',') arr++;
        if (*arr == ']' || *arr == '\0') break;

        if (*arr == '"') {
            /* String value like "node_001" or "broadcast" */
            arr++;
            char node_str[32];
            uint8_t si = 0;
            while (*arr != '"' && *arr != '\0' && si < sizeof(node_str) - 1) {
                node_str[si++] = *arr++;
            }
            node_str[si] = '\0';
            if (*arr == '"') arr++;

            if (strcmp(node_str, "broadcast") == 0 || strcmp(node_str, "all") == 0) {
                ids_out[*count_out] = 0xFFFF;
            } else {
                /* Try "node_001" pattern */
                const char *underscore = strchr(node_str, '_');
                if (underscore != NULL) {
                    ids_out[*count_out] = (uint16_t)atoi(underscore + 1);
                } else {
                    ids_out[*count_out] = (uint16_t)atoi(node_str);
                }
            }
            (*count_out)++;
        } else if (*arr >= '0' && *arr <= '9') {
            /* Numeric value */
            int val = 0;
            while (*arr >= '0' && *arr <= '9') {
                val = val * 10 + (*arr - '0');
                arr++;
            }
            if (val == 65535) {
                ids_out[*count_out] = 0xFFFF;
            } else {
                ids_out[*count_out] = (uint16_t)val;
            }
            (*count_out)++;
        } else {
            arr++;
        }
    }

    /* If no nodes parsed, default broadcast */
    if (*count_out == 0) {
        ids_out[0] = 1;
        *count_out = 1;
    }
}

/* ============================================================================
 * Hash Function
 * ============================================================================ */

uint32_t ss928_protocol_task_hash(const char *task_id)
{
    if (task_id == NULL || task_id[0] == '\0') return 0;

    /* DJB2 hash */
    uint32_t hash = 5381;
    while (*task_id) {
        hash = ((hash << 5) + hash) + (uint8_t)(*task_id);
        task_id++;
    }
    return hash;
}

/* ============================================================================
 * Protocol Parsers
 * ============================================================================ */

bool ss928_protocol_parse_sequence_start(const char *line, ss928_sequence_cmd_t *out)
{
    if (line == NULL || out == NULL) return false;

    memset(out, 0, sizeof(*out));

    /* Top-level fields */
    json_get_string(line, "type", out->type, sizeof(out->type));
    if (strcmp(out->type, "sequence_start") != 0) return false;

    int val;
    if (json_get_int(line, "seq", &val)) out->seq = (uint32_t)val;
    json_get_string(line, "task_id", out->task_id, sizeof(out->task_id));

    /* Data fields — search within "data" section */
    const char *data_pos = strstr(line, "\"data\"");
    const char *data_start = data_pos;
    if (data_pos == NULL) data_start = line; /* Flat structure, no data nesting */

    if (json_get_int(data_start, "mode", &val)) out->mode = val;
    if (json_get_int(data_start, "seconds", &val)) out->seconds = val;
    if (json_get_int(data_start, "duration", &val)) out->duration = val;
    if (json_get_int(data_start, "extraction_mode", &val)) out->extraction_mode = val;

    int led_val;
    if (json_get_int(data_start, "led_period_ms", &led_val)) out->led_period_ms = (uint32_t)led_val;
    if (json_get_int(data_start, "led_on_ms", &led_val)) out->led_on_ms = (uint16_t)led_val;
    if (json_get_int(data_start, "led_start_delay_ms", &led_val)) out->led_start_delay_ms = (uint16_t)led_val;
    if (json_get_int(data_start, "led_pre_on_ms", &led_val)) out->led_pre_on_ms = (uint16_t)led_val;

    /* Parse target nodes */
    parse_target_nodes(data_start, out->target_node_ids, &out->target_node_count);

    return true;
}

bool ss928_protocol_parse_sequence_stop(const char *line, ss928_sequence_cmd_t *out)
{
    if (line == NULL || out == NULL) return false;

    memset(out, 0, sizeof(*out));

    json_get_string(line, "type", out->type, sizeof(out->type));
    if (strcmp(out->type, "sequence_stop") != 0) return false;

    int val;
    if (json_get_int(line, "seq", &val)) out->seq = (uint32_t)val;
    json_get_string(line, "task_id", out->task_id, sizeof(out->task_id));

    return true;
}

static bool parse_reason(const char *line, char *reason, uint32_t reason_len)
{
    return json_get_string(line, "reason", reason, reason_len);
}

/* ============================================================================
 * Main Dispatch
 * ============================================================================ */

bool ss928_protocol_handle_line(const char *line)
{
    if (line == NULL || line[0] == '\0') return false;

    char type[SS928_TYPE_MAX_LEN];
    if (!json_get_string(line, "type", type, sizeof(type))) {
        osal_printk("[SS928_PROTO] Cannot parse type from line.\r\n");
        ss928_uart_send_error("", "json_parse_failed", "Missing type field");
        return false;
    }

    osal_printk("[SS928_PROTO] Received: type=%s\r\n", type);

    if (strcmp(type, "sequence_start") == 0) {
        ss928_sequence_cmd_t cmd;
        if (!ss928_protocol_parse_sequence_start(line, &cmd)) {
            osal_printk("[SS928_PROTO] Failed to parse sequence_start.\r\n");
            ss928_uart_send_error("", "json_parse_failed", "Cannot parse sequence_start");
            return false;
        }

        /* Send ACK to SS928 immediately */
        ss928_uart_send_ack(cmd.task_id, cmd.seq, "sequence_start", "received");

        /* Start measurement sequence */
        if (!measure_sequence_start(&cmd)) {
            osal_printk("[SS928_PROTO] measure_sequence_start failed.\r\n");
            ss928_uart_send_error(cmd.task_id, "sequence_start_failed",
                                  "Failed to start measurement sequence");
            return false;
        }

        return true;
    }

    if (strcmp(type, "sequence_stop") == 0) {
        ss928_sequence_cmd_t cmd;
        if (!ss928_protocol_parse_sequence_stop(line, &cmd)) {
            osal_printk("[SS928_PROTO] Failed to parse sequence_stop.\r\n");
            ss928_uart_send_error("", "json_parse_failed", "Cannot parse sequence_stop");
            return false;
        }

        char reason[64];
        memset(reason, 0, sizeof(reason));
        parse_reason(line, reason, sizeof(reason));
        if (reason[0] == '\0') {
            snprintf(reason, sizeof(reason), "unknown");
        }

        if (!measure_sequence_stop(cmd.task_id, reason)) {
            osal_printk("[SS928_PROTO] measure_sequence_stop failed.\r\n");
            /* Still send ACK even if stop had issues */
        }

        ss928_uart_send_ack(cmd.task_id, cmd.seq, "sequence_stop", "received");
        return true;
    }

    if (strcmp(type, "get_status") == 0) {
        ss928_uart_send_status_report();
        return true;
    }

    if (strcmp(type, "emergency_off") == 0) {
        measure_sequence_emergency_off();
        ss928_uart_send_ack("", 0, "emergency_off", "executed");
        return true;
    }

    /* Unknown type */
    osal_printk("[SS928_PROTO] Unknown message type: %s\r\n", type);
    ss928_uart_send_error("", "unknown_type", type);
    return false;
}
