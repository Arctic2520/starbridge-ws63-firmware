/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Remote light control module.
 *              Allocates cmd_seq, builds SLE command packets,
 *              sends via SLE, and updates system status.
 */

#ifndef REMOTE_LIGHT_CONTROL_H
#define REMOTE_LIGHT_CONTROL_H

#include <stdint.h>
#include <stdbool.h>
#include "control_command.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Send a light control command to a remote node via SLE.
 * @param user_cmd   Validated user trigger command.
 * @param cmd_seq_out Output: assigned command sequence number (may be NULL).
 * @return true if command was sent successfully.
 */
bool remote_light_control_send(const user_trigger_cmd_t *user_cmd,
                               uint32_t *cmd_seq_out);

/**
 * @brief Send an OFF command to immediately turn off remote light.
 * @param target_node_id Target remote node ID.
 * @return true if command was sent successfully.
 */
bool remote_light_control_off(uint16_t target_node_id);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* REMOTE_LIGHT_CONTROL_H */
