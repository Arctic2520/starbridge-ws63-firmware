/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Measurement sequence controller header.
 */

#ifndef MEASURE_SEQUENCE_H
#define MEASURE_SEQUENCE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../protocol/ss928_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

bool measure_sequence_init(void);
bool measure_sequence_start(const ss928_sequence_cmd_t *cmd);
bool measure_sequence_stop(const char *task_id, const char *reason);
bool measure_sequence_emergency_off(void);
bool measure_sequence_check_timeout(void);
bool measure_sequence_is_running(void);
const char *measure_sequence_get_task_id(void);
void measure_sequence_copy_task_id(char *out_buf, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* MEASURE_SEQUENCE_H */
