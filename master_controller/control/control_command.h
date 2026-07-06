/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Control command parser and validator.
 *              Unified entry point for user trigger commands from WiFi or SLE.
 */

#ifndef CONTROL_COMMAND_H
#define CONTROL_COMMAND_H

#include <stdint.h>
#include <stdbool.h>
#include "../sle/sle_packet.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Data Structures
 * ============================================================================ */

typedef struct {
    uint16_t target_node_id;       /* Target remote node ID */
    uint8_t mode;                  /* remote_light_mode_t */
    uint16_t freq_hz;              /* Blink frequency (Hz) */
    uint16_t on_time_ms;           /* ON time per cycle (ms) */
    uint32_t duration_ms;          /* Total duration (ms) */
    uint16_t start_delay_ms;       /* Start delay (ms) */
    uint16_t repeat_count;         /* Repeat count for BURST mode */
    uint8_t duty_percent;          /* Duty cycle percent (1-99) */
} user_trigger_cmd_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Validate a user trigger command's parameters.
 * @param cmd     Command to validate.
 * @param err     Error message buffer (may be NULL).
 * @param err_len Size of error message buffer.
 * @return true if all parameters are within valid range.
 */
bool control_command_validate(const user_trigger_cmd_t *cmd, char *err, uint32_t err_len);

/**
 * @brief Handle a validated user trigger command.
 *        Validates, then dispatches to remote_light_control.
 * @param cmd         Command to handle.
 * @param cmd_seq_out Output: assigned command sequence number (may be NULL).
 * @return true if command was successfully dispatched.
 */
bool control_command_handle_trigger(const user_trigger_cmd_t *cmd, uint32_t *cmd_seq_out);

/**
 * @brief Parse a JSON trigger command string into user_trigger_cmd_t.
 * @param json_str  JSON string to parse.
 * @param cmd_out   Output command structure.
 * @return true if parsing succeeds.
 */
bool control_command_parse_json(const char *json_str, user_trigger_cmd_t *cmd_out);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* CONTROL_COMMAND_H */
