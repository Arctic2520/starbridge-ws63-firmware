/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE connected 1-to-1 remote light command sender.
 *              Sends light control commands to the connected remote StarFlash node
 *              via SSAP notify. No broadcast — single connection only.
 */

#ifndef SLE_REMOTE_CMD_H
#define SLE_REMOTE_CMD_H

#include <stdint.h>
#include <stdbool.h>
#include "sle_packet.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize the SLE remote command module.
 * @return true on success.
 */
bool sle_remote_cmd_init(void);

/**
 * @brief Send a remote light command packet via connected SLE notify.
 *        Checks for remote connection before sending.
 * @param cmd Pointer to the command packet.
 * @return true if sent successfully.
 */
bool sle_remote_send_light_cmd(const remote_light_cmd_packet_t *cmd);

/**
 * @brief Convenience: send a blink command.
 */
bool sle_remote_send_light_blink(uint16_t target_node_id,
                                 uint16_t freq_hz,
                                 uint16_t on_time_ms,
                                 uint32_t duration_ms,
                                 uint16_t start_delay_ms);

/**
 * @brief Convenience: send an off command.
 */
bool sle_remote_send_light_off(uint16_t target_node_id);

/**
 * @brief Send a LED sequence START command to a remote node via SLE.
 * @param target_node_id  Target node ID (or SLE_TARGET_BROADCAST).
 * @param task_hash       Hash of task_id for remote association.
 * @param period_ms       LED blink period in milliseconds.
 * @param on_time_ms      LED on time per cycle in milliseconds.
 * @param duration_ms     Total duration (0 = until STOP).
 * @param start_delay_ms  Delay before starting in milliseconds.
 * @param extraction_mode 0=corner, 1=spot (pass-through).
 * @param cmd_seq_out     Output: assigned command sequence number (may be NULL).
 * @return true if sent successfully.
 */
bool sle_remote_send_sequence_start(uint16_t target_node_id,
                                    uint32_t task_hash,
                                    uint32_t period_ms,
                                    uint16_t on_time_ms,
                                    uint32_t duration_ms,
                                    uint16_t start_delay_ms,
                                    uint8_t extraction_mode,
                                    uint32_t *cmd_seq_out);

/**
 * @brief Send a LED sequence STOP command to a remote node via SLE.
 * @param target_node_id  Target node ID (or SLE_TARGET_BROADCAST).
 * @param task_hash       Hash of task_id for remote association.
 * @param cmd_seq_out     Output: assigned command sequence number (may be NULL).
 * @return true if sent successfully.
 */
bool sle_remote_send_sequence_stop(uint16_t target_node_id,
                                   uint32_t task_hash,
                                   uint32_t *cmd_seq_out);

/**
 * @brief Broadcast a raw packet to all connected nodes.
 *        In single-connection mode, delegates to sle_send_packet().
 *        In multi-connection mode, iterates all conn_id[] entries.
 * @param pkt  Raw packet data.
 * @param len  Packet length in bytes.
 * @return true if sent to at least one node.
 */
bool sle_remote_broadcast_packet(const uint8_t *pkt, uint16_t len);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SLE_REMOTE_CMD_H */
