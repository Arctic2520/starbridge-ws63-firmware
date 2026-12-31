/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SS928 UART JSON Line protocol parser.
 */

#ifndef SS928_PROTOCOL_H
#define SS928_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SS928_MAX_TARGET_NODES    8
#define SS928_TASK_ID_MAX_LEN     64
#define SS928_TYPE_MAX_LEN        32

typedef struct {
    char type[SS928_TYPE_MAX_LEN];
    uint32_t seq;
    char task_id[SS928_TASK_ID_MAX_LEN];

    uint16_t target_node_ids[SS928_MAX_TARGET_NODES];
    uint8_t target_node_count;

    int mode;
    int seconds;
    int duration;
    int extraction_mode;

    uint32_t led_period_ms;
    uint16_t led_on_ms;
    uint16_t led_start_delay_ms;
    uint16_t led_pre_on_ms;
} ss928_sequence_cmd_t;

bool ss928_protocol_handle_line(const char *line);
bool ss928_protocol_parse_sequence_start(const char *line, ss928_sequence_cmd_t *out);
bool ss928_protocol_parse_sequence_stop(const char *line, ss928_sequence_cmd_t *out);
uint32_t ss928_protocol_task_hash(const char *task_id);

#ifdef __cplusplus
}
#endif

#endif /* SS928_PROTOCOL_H */
