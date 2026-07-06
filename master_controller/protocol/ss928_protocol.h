/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SS928 UART JSON Line protocol parser.
 *              Parses sequence_start / sequence_stop / get_status / emergency_off
 *              and dispatches to measure_sequence.
 */

#ifndef SS928_PROTOCOL_H
#define SS928_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Constants
 * ============================================================================ */
#define SS928_MAX_TARGET_NODES    8
#define SS928_TASK_ID_MAX_LEN     64
#define SS928_TYPE_MAX_LEN        32

/* ============================================================================
 * Data Structures
 * ============================================================================ */

typedef struct {
    char type[SS928_TYPE_MAX_LEN];
    uint32_t seq;
    char task_id[SS928_TASK_ID_MAX_LEN];

    uint16_t target_node_ids[SS928_MAX_TARGET_NODES];
    uint8_t target_node_count;

    int mode;               /* 0=local picture, 1=camera real-time */
    int seconds;            /* SS928 sampling interval (seconds) */
    int duration;           /* Total duration (seconds), 0 = until stop */
    int extraction_mode;    /* 0=corner, 1=spot */

    uint32_t led_period_ms;
    uint16_t led_on_ms;
    uint16_t led_start_delay_ms;
    uint16_t led_pre_on_ms;
} ss928_sequence_cmd_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Handle a complete JSON line from SS928 UART2.
 *        Extracts "type" field and dispatches to appropriate handler.
 * @param line  Null-terminated JSON line (without \n).
 * @return true if line was handled successfully.
 */
bool ss928_protocol_handle_line(const char *line);

/**
 * @brief Parse a sequence_start JSON line into a command structure.
 * @param line  JSON line string.
 * @param out   Output command structure (filled on success).
 * @return true if parsing succeeded.
 */
bool ss928_protocol_parse_sequence_start(const char *line, ss928_sequence_cmd_t *out);

/**
 * @brief Parse a sequence_stop JSON line, extracting task_id and reason.
 *        Fills task_id and type in out. reason is not stored in the struct;
 *        caller can extract from the data section separately.
 * @param line  JSON line string.
 * @param out   Output command structure (fills task_id, type, seq).
 * @return true if parsing succeeded.
 */
bool ss928_protocol_parse_sequence_stop(const char *line, ss928_sequence_cmd_t *out);

/**
 * @brief Compute a simple hash of a task_id string for SLE packet association.
 * @param task_id  Task ID string (may be empty).
 * @return 32-bit hash value.
 */
uint32_t ss928_protocol_task_hash(const char *task_id);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SS928_PROTOCOL_H */
