/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SS928 UART JSON Line protocol parser powered by json_lite.
 */

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ss928_protocol.h"
#include "json_lite.h"

#ifndef STARBRIDGE_HOST_TEST
#include "soc_osal.h"
#include "../control/measure_sequence.h"
#include "../uart/ss928_uart.h"
#endif

static void parse_target_nodes(const char *json_scope, uint16_t *ids_out, uint8_t *count_out)
{
    *count_out = 0;

    const char *arr = json_lite_find_array(json_scope, "target_nodes");
    if (arr == NULL) {
        ids_out[0] = 1;
        *count_out = 1;
        return;
    }
    arr++; /* skip '[' */

    while (*count_out < SS928_MAX_TARGET_NODES) {
        while (*arr == ' ' || *arr == '\t' || *arr == '\n' || *arr == '\r' || *arr == ',') {
            arr++;
        }
        if (*arr == ']' || *arr == '\0') {
            break;
        }

        if (*arr == '"') {
            arr++;
            char node_str[32];
            size_t si = 0;
            while (*arr != '"' && *arr != '\0' && si + 1U < sizeof(node_str)) {
                node_str[si++] = *arr++;
            }
            node_str[si] = '\0';
            if (*arr == '"') {
                arr++;
            }

            if (strcmp(node_str, "broadcast") == 0 || strcmp(node_str, "all") == 0) {
                ids_out[*count_out] = 0xFFFFU;
                (*count_out)++;
            } else {
                const char *underscore = strchr(node_str, '_');
                int parsed = atoi((underscore != NULL) ? (underscore + 1) : node_str);
                if (parsed > 0 && parsed <= 65535) {
                    ids_out[*count_out] = (uint16_t)parsed;
                    (*count_out)++;
                }
            }
        } else if (*arr >= '0' && *arr <= '9') {
            uint32_t val = 0;
            while (*arr >= '0' && *arr <= '9') {
                val = val * 10U + (uint32_t)(*arr - '0');
                if (val > 65535U) val = 65535U;
                arr++;
            }
            if (val > 0) {
                ids_out[*count_out] = (uint16_t)val;
                (*count_out)++;
            }
        } else {
            arr++;
        }
    }

    if (*count_out == 0) {
        ids_out[0] = 1;
        *count_out = 1;
    }
}

uint32_t ss928_protocol_task_hash(const char *task_id)
{
    if (task_id == NULL || task_id[0] == '\0') {
        return 0;
    }
    uint32_t hash = 5381U;
    while (*task_id != '\0') {
        hash = ((hash << 5) + hash) + (uint8_t)(*task_id);
        task_id++;
    }
    return hash;
}

bool ss928_protocol_parse_sequence_start(const char *line, ss928_sequence_cmd_t *out)
{
    if (line == NULL || out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    if (!json_lite_get_string(line, "type", out->type, sizeof(out->type)) ||
        strcmp(out->type, "sequence_start") != 0) {
        return false;
    }

    uint32_t uval = 0;
    if (json_lite_get_uint32(line, "seq", &uval)) {
        out->seq = uval;
    }
    (void)json_lite_get_string(line, "task_id", out->task_id, sizeof(out->task_id));

    const char *data_obj = json_lite_find_object(line, "data");
    const char *scope = (data_obj != NULL) ? data_obj : line;

    int32_t ival = 0;
    if (json_lite_get_int(scope, "mode", &ival))            out->mode = (int)ival;
    if (json_lite_get_int(scope, "seconds", &ival))         out->seconds = (int)ival;
    if (json_lite_get_int(scope, "duration", &ival))        out->duration = (int)ival;
    if (json_lite_get_int(scope, "extraction_mode", &ival)) out->extraction_mode = (int)ival;

    if (json_lite_get_uint32(scope, "led_period_ms", &uval)) {
        out->led_period_ms = uval;
    }
    if (json_lite_get_uint32(scope, "led_on_ms", &uval) && uval <= 65535U) {
        out->led_on_ms = (uint16_t)uval;
    }
    if (json_lite_get_uint32(scope, "led_start_delay_ms", &uval) && uval <= 65535U) {
        out->led_start_delay_ms = (uint16_t)uval;
    }
    if (json_lite_get_uint32(scope, "led_pre_on_ms", &uval) && uval <= 65535U) {
        out->led_pre_on_ms = (uint16_t)uval;
    }

    parse_target_nodes(scope, out->target_node_ids, &out->target_node_count);
    return true;
}

bool ss928_protocol_parse_sequence_stop(const char *line, ss928_sequence_cmd_t *out)
{
    if (line == NULL || out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    if (!json_lite_get_string(line, "type", out->type, sizeof(out->type)) ||
        strcmp(out->type, "sequence_stop") != 0) {
        return false;
    }

    uint32_t uval = 0;
    if (json_lite_get_uint32(line, "seq", &uval)) {
        out->seq = uval;
    }
    (void)json_lite_get_string(line, "task_id", out->task_id, sizeof(out->task_id));
    return true;
}

#ifndef STARBRIDGE_HOST_TEST

bool ss928_protocol_handle_line(const char *line)
{
    if (line == NULL || line[0] == '\0') {
        return false;
    }

    char type[SS928_TYPE_MAX_LEN];
    if (!json_lite_get_string(line, "type", type, sizeof(type))) {
        osal_printk("[SS928_PROTO] Cannot parse type from line.\r\n");
        ss928_uart_send_error("", "json_parse_failed", "Missing type field");
        return false;
    }

    osal_printk("[SS928_PROTO] Received: type=%s\r\n", type);

    if (strcmp(type, "sequence_start") == 0) {
        ss928_sequence_cmd_t cmd;
        if (!ss928_protocol_parse_sequence_start(line, &cmd)) {
            ss928_uart_send_error("", "json_parse_failed", "Cannot parse sequence_start");
            return false;
        }

        ss928_uart_send_ack(cmd.task_id, cmd.seq, "sequence_start", "received");

        if (!measure_sequence_start(&cmd)) {
            ss928_uart_send_error(cmd.task_id, "sequence_start_failed",
                                  "Failed to start measurement sequence");
            return false;
        }
        return true;
    }

    if (strcmp(type, "sequence_stop") == 0) {
        ss928_sequence_cmd_t cmd;
        if (!ss928_protocol_parse_sequence_stop(line, &cmd)) {
            ss928_uart_send_error("", "json_parse_failed", "Cannot parse sequence_stop");
            return false;
        }

        char reason[64] = { 0 };
        const char *data_obj = json_lite_find_object(line, "data");
        if (!json_lite_get_string((data_obj != NULL) ? data_obj : line, "reason", reason, sizeof(reason)) ||
            reason[0] == '\0') {
            snprintf(reason, sizeof(reason), "unknown");
        }

        (void)measure_sequence_stop(cmd.task_id, reason);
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

    osal_printk("[SS928_PROTO] Unknown message type: %s\r\n", type);
    ss928_uart_send_error("", "unknown_type", type);
    return false;
}

#endif /* STARBRIDGE_HOST_TEST */
