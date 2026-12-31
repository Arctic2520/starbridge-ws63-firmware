/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Remote light control module header.
 */

#ifndef REMOTE_LIGHT_CONTROL_H
#define REMOTE_LIGHT_CONTROL_H

#include <stdint.h>
#include <stdbool.h>
#include "control_command.h"

#ifdef __cplusplus
extern "C" {
#endif

bool remote_light_control_send(const user_trigger_cmd_t *user_cmd, uint32_t *cmd_seq_out);
bool remote_light_control_off(uint16_t target_node_id);

#ifdef __cplusplus
}
#endif

#endif /* REMOTE_LIGHT_CONTROL_H */
