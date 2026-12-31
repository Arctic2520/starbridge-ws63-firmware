/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Thread-safe remote node registry header.
 */

#ifndef NODE_REGISTRY_H
#define NODE_REGISTRY_H

#include <stdint.h>
#include <stdbool.h>
#include "sle_packet.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CONFIG_REMOTE_NODE_MAX
#define CONFIG_REMOTE_NODE_MAX    8
#endif
#define NODE_REGISTRY_MAX_NODES   CONFIG_REMOTE_NODE_MAX

typedef struct {
    uint16_t node_id;
    uint16_t conn_id;
    bool online;
    uint32_t last_seen_ms;
    uint32_t last_ack_seq;
    uint8_t led_state;
    int8_t rssi;
    uint32_t fault_flags;
    remote_node_status_packet_t last_status;
} remote_node_info_t;

void node_registry_init(void);
void node_registry_on_connected(uint16_t conn_id, uint16_t node_id);
void node_registry_on_disconnected(uint16_t conn_id);
void node_registry_on_ack(const remote_light_ack_packet_t *ack);
void node_registry_on_status(const remote_node_status_packet_t *status);
bool node_registry_get_copy(uint16_t node_id, remote_node_info_t *out_info);
uint8_t node_registry_snapshot(remote_node_info_t *out, uint8_t max_count);

#ifdef __cplusplus
}
#endif

#endif /* NODE_REGISTRY_H */
