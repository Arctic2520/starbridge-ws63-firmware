/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Node registry implementation.
 *              Tracks up to NODE_REGISTRY_MAX_NODES remote nodes.
 */

#include <string.h>
#include <stdio.h>
#include "soc_osal.h"
#include "tcxo.h"
#include "node_registry.h"

/* ============================================================================
 * Static State
 * ============================================================================ */
static remote_node_info_t g_nodes[NODE_REGISTRY_MAX_NODES];
static uint8_t g_node_count = 0;

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

static uint32_t get_now_ms(void)
{
    return (uint32_t)(uapi_tcxo_get_us() / 1000ULL);
}

/* Find node by node_id, returns index or -1 */
static int find_node(uint16_t node_id)
{
    for (uint8_t i = 0; i < g_node_count; i++) {
        if (g_nodes[i].node_id == node_id) {
            return (int)i;
        }
    }
    return -1;
}

/* Add a new node slot, returns index or -1 if full */
static int add_node_slot(uint16_t node_id)
{
    if (g_node_count >= NODE_REGISTRY_MAX_NODES) {
        /* Look for an offline node to replace */
        for (uint8_t i = 0; i < NODE_REGISTRY_MAX_NODES; i++) {
            if (!g_nodes[i].online) {
                memset(&g_nodes[i], 0, sizeof(g_nodes[i]));
                g_nodes[i].node_id = node_id;
                return (int)i;
            }
        }
        return -1; /* All online, no room */
    }

    int idx = (int)g_node_count;
    g_node_count++;
    memset(&g_nodes[idx], 0, sizeof(g_nodes[idx]));
    g_nodes[idx].node_id = node_id;
    return idx;
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void node_registry_init(void)
{
    memset(g_nodes, 0, sizeof(g_nodes));
    g_node_count = 0;
    osal_printk("[NODE_REG] Initialized (max %u nodes).\r\n", NODE_REGISTRY_MAX_NODES);
}

void node_registry_on_connected(uint16_t conn_id, uint16_t node_id)
{
    int idx = find_node(node_id);
    if (idx < 0) {
        idx = add_node_slot(node_id);
    }
    if (idx >= 0) {
        g_nodes[idx].online = true;
        g_nodes[idx].last_seen_ms = get_now_ms();
        osal_printk("[NODE_REG] Node %u (conn=%u) connected (slot %d).\r\n",
                    node_id, conn_id, idx);
    } else {
        osal_printk("[NODE_REG] Cannot add node %u — registry full.\r\n", node_id);
    }
}

void node_registry_on_disconnected(uint16_t conn_id)
{
    /* Search by conn_id tracking would need a mapping table;
     * for now, mark the first online node as disconnected for 1-to-1 mode. */
    (void)conn_id;
    for (uint8_t i = 0; i < g_node_count; i++) {
        if (g_nodes[i].online) {
            g_nodes[i].online = false;
            g_nodes[i].last_seen_ms = get_now_ms();
            osal_printk("[NODE_REG] Node %u disconnected.\r\n", g_nodes[i].node_id);
            break;
        }
    }
}

void node_registry_on_ack(const remote_light_ack_packet_t *ack)
{
    if (ack == NULL) return;

    int idx = find_node(ack->node_id);
    if (idx < 0) {
        idx = add_node_slot(ack->node_id);
    }
    if (idx < 0) return;

    g_nodes[idx].online = true;
    g_nodes[idx].last_ack_seq = ack->cmd_seq;
    g_nodes[idx].led_state = ack->light_state;
    g_nodes[idx].last_seen_ms = get_now_ms();

    osal_printk("[NODE_REG] ACK from node=%u cmd_seq=%lu result=%u led=%u\r\n",
                ack->node_id, (unsigned long)ack->cmd_seq,
                ack->result, ack->light_state);
}

void node_registry_on_status(const remote_node_status_packet_t *status)
{
    if (status == NULL) return;

    int idx = find_node(status->node_id);
    if (idx < 0) {
        idx = add_node_slot(status->node_id);
    }
    if (idx < 0) return;

    g_nodes[idx].online = (status->online != 0);
    g_nodes[idx].led_state = status->led_state;
    g_nodes[idx].last_ack_seq = status->last_cmd_seq;
    g_nodes[idx].rssi = status->rssi;
    g_nodes[idx].fault_flags = status->fault_flags;
    g_nodes[idx].last_seen_ms = get_now_ms();

    /* Copy full status snapshot */
    memcpy(&g_nodes[idx].last_status, status,
           sizeof(remote_node_status_packet_t));

    osal_printk("[NODE_REG] Status from node=%u led=%u rssi=%d solar=%umV bat=%umV\r\n",
                status->node_id, status->led_state, (int)status->rssi,
                status->solar_mv, status->battery_mv);
}

const remote_node_info_t *node_registry_get(uint16_t node_id)
{
    int idx = find_node(node_id);
    if (idx < 0) return NULL;
    return &g_nodes[idx];
}

uint8_t node_registry_snapshot(remote_node_info_t *out, uint8_t max_count)
{
    if (out == NULL || max_count == 0) return 0;

    uint8_t count = 0;
    for (uint8_t i = 0; i < g_node_count && count < max_count; i++) {
        if (g_nodes[i].online || g_nodes[i].last_seen_ms > 0) {
            memcpy(&out[count], &g_nodes[i], sizeof(remote_node_info_t));
            count++;
        }
    }
    return count;
}
