/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Control command parser and validator header.
 */

#ifndef CONTROL_COMMAND_H
#define CONTROL_COMMAND_H

#include <stdint.h>
#include <stdbool.h>
#include "sle_packet.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t target_node_id;
    uint8_t mode;
    uint16_t freq_hz;
    uint16_t on_time_ms;
    uint32_t duration_ms;
    uint16_t start_delay_ms;
    uint16_t repeat_count;
    uint8_t duty_percent;
} user_trigger_cmd_t;

bool control_command_validate(const user_trigger_cmd_t *cmd, char *err, uint32_t err_len);
bool control_command_handle_trigger(const user_trigger_cmd_t *cmd, uint32_t *cmd_seq_out);
bool control_command_parse_json(const char *json_str, user_trigger_cmd_t *cmd_out);

#ifdef __cplusplus
}
#endif

#endif /* CONTROL_COMMAND_H */
