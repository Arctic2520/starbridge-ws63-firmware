/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Remote node registry — tracks connected remote nodes,
 *              their ACK state, LED state, and telemetry.
 */

#ifndef NODE_REGISTRY_H
#define NODE_REGISTRY_H

#include <stdint.h>
#include <stdbool.h>
#include "sle_packet.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_REMOTE_NODE_MAX
#define CONFIG_REMOTE_NODE_MAX    8
#endif
#define NODE_REGISTRY_MAX_NODES   CONFIG_REMOTE_NODE_MAX

/* ============================================================================
 * Data Structures
 * ============================================================================ */

typedef struct {
    uint16_t node_id;
    bool online;
    uint32_t last_seen_ms;             /* Last time we heard from this node */
    uint32_t last_ack_seq;             /* Last ACK sequence received */
    uint8_t led_state;                 /* 0=off, 1=on, 2=blinking */
    int8_t rssi;                       /* Signal strength in dBm */
    uint32_t fault_flags;              /* Node-specific fault flags */
    remote_node_status_packet_t last_status;  /* Full last status snapshot */
} remote_node_info_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize the node registry.
 */
void node_registry_init(void);

/**
 * @brief Register that a node has connected.
 * @param conn_id  SLE connection ID (used as index).
 * @param node_id  Remote node ID.
 */
void node_registry_on_connected(uint16_t conn_id, uint16_t node_id);

/**
 * @brief Register that a node has disconnected.
 * @param conn_id  SLE connection ID.
 */
void node_registry_on_disconnected(uint16_t conn_id);

/**
 * @brief Process a received ACK from a remote node.
 * @param ack  Pointer to the ACK packet.
 */
void node_registry_on_ack(const remote_light_ack_packet_t *ack);

/**
 * @brief Process a received remote status packet.
 * @param status  Pointer to the status packet.
 */
void node_registry_on_status(const remote_node_status_packet_t *status);

/**
 * @brief Get info for a specific node.
 * @param node_id  Remote node ID.
 * @return Pointer to node info, or NULL if not found.
 */
const remote_node_info_t *node_registry_get(uint16_t node_id);

/**
 * @brief Snapshot all known remote nodes into an output buffer.
 * @param out        Output buffer array.
 * @param max_count  Maximum number of entries to fill.
 * @return Number of nodes written.
 */
uint8_t node_registry_snapshot(remote_node_info_t *out, uint8_t max_count);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* NODE_REGISTRY_H */
