/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Measurement sequence controller.
 *              Receives SS928 sequence_start/stop commands,
 *              translates them to SLE LED_SEQ_START/STOP packets,
 *              and manages the measurement task lifecycle.
 *              Does NOT trigger GPIO03/GPIO04 or send capture_now.
 */

#ifndef MEASURE_SEQUENCE_H
#define MEASURE_SEQUENCE_H

#include <stdint.h>
#include <stdbool.h>
#include "../protocol/ss928_protocol.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize the measurement sequence module.
 * @return true on success.
 */
bool measure_sequence_init(void);

/**
 * @brief Start a measurement sequence.
 *        Sends LED_SEQ_START via SLE, does NOT wait for remote ACK.
 *        Does NOT fire GPIO03/GPIO04 or send capture_now.
 * @param cmd  Parsed SS928 sequence_start command.
 * @return true if sequence was started.
 */
bool measure_sequence_start(const ss928_sequence_cmd_t *cmd);

/**
 * @brief Stop the current measurement sequence.
 *        Sends LED_SEQ_STOP via SLE, sends ACK to SS928,
 *        resets local state to idle.
 * @param task_id  Task ID to stop.
 * @param reason   Stop reason (e.g. "duration_finished", "manual_stop").
 * @return true if stop was executed.
 */
bool measure_sequence_stop(const char *task_id, const char *reason);

/**
 * @brief Emergency off — immediately stop all sequences.
 *        Sends LED_SEQ_OFF to all nodes, resets all state.
 * @return true.
 */
bool measure_sequence_emergency_off(void);

/**
 * @brief Check and handle sequence duration timeout.
 *        If the sequence duration has expired, auto-sends LED_SEQ_STOP
 *        and resets to idle. Should be called periodically from status task.
 * @return true if auto-stopped.
 */
bool measure_sequence_check_timeout(void);

/**
 * @brief Check if a measurement sequence is currently running.
 * @return true if running.
 */
bool measure_sequence_is_running(void);

/**
 * @brief Get the current task ID string.
 * @return Task ID string (empty string if not running).
 */
const char *measure_sequence_get_task_id(void);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* MEASURE_SEQUENCE_H */
