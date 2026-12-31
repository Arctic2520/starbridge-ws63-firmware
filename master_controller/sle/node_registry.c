/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Mutex-protected remote node registry implementation.
 */

#include <string.h>
#include "soc_osal.h"
#include "osal_mutex.h"
#include "tcxo.h"
#include "node_registry.h"

static remote_node_info_t g_nodes[NODE_REGISTRY_MAX_NODES];
static uint8_t g_node_count = 0;
static osal_mutex g_reg_mutex;
static bool g_reg_mutex_ready = false;

static void reg_lock(void)
{
    if (g_reg_mutex_ready) {
        (void)osal_mutex_lock(&g_reg_mutex);
    }
}

static void reg_unlock(void)
{
    if (g_reg_mutex_ready) {
        osal_mutex_unlock(&g_reg_mutex);
    }
}

static uint32_t get_now_ms(void)
{
    return (uint32_t)(uapi_tcxo_get_us() / 1000ULL);
}

static int find_node_locked(uint16_t node_id)
{
    for (uint8_t i = 0; i < g_node_count; i++) {
        if (g_nodes[i].node_id == node_id) {
            return (int)i;
        }
    }
    return -1;
}

static int add_node_slot_locked(uint16_t node_id)
{
    if (g_node_count >= NODE_REGISTRY_MAX_NODES) {
        for (uint8_t i = 0; i < NODE_REGISTRY_MAX_NODES; i++) {
            if (!g_nodes[i].online) {
                memset(&g_nodes[i], 0, sizeof(g_nodes[i]));
                g_nodes[i].node_id = node_id;
                g_nodes[i].conn_id = 0xFFFFU;
                return (int)i;
            }
        }
        return -1;
    }

    int idx = (int)g_node_count++;
    memset(&g_nodes[idx], 0, sizeof(g_nodes[idx]));
    g_nodes[idx].node_id = node_id;
    g_nodes[idx].conn_id = 0xFFFFU;
    return idx;
}

void node_registry_init(void)
{
    if (!g_reg_mutex_ready && osal_mutex_init(&g_reg_mutex) == OSAL_SUCCESS) {
        g_reg_mutex_ready = true;
    }

    reg_lock();
    memset(g_nodes, 0, sizeof(g_nodes));
    g_node_count = 0;
    reg_unlock();

    osal_printk("[NODE_REG] Initialized (max %u nodes).\r\n", NODE_REGISTRY_MAX_NODES);
}

void node_registry_on_connected(uint16_t conn_id, uint16_t node_id)
{
    reg_lock();
    int idx = find_node_locked(node_id);
    if (idx < 0) {
        idx = add_node_slot_locked(node_id);
    }
    if (idx >= 0) {
        g_nodes[idx].conn_id = conn_id;
        g_nodes[idx].online = true;
        g_nodes[idx].last_seen_ms = get_now_ms();
    }
    reg_unlock();

    if (idx >= 0) {
        osal_printk("[NODE_REG] Node %u (conn=%u) connected (slot %d).\r\n",
                    node_id, conn_id, idx);
    }
}

void node_registry_on_disconnected(uint16_t conn_id)
{
    uint16_t disc_node = 0;
    bool found = false;

    reg_lock();
    for (uint8_t i = 0; i < g_node_count; i++) {
        if (g_nodes[i].online && (g_nodes[i].conn_id == conn_id || g_node_count == 1)) {
            g_nodes[i].online = false;
            g_nodes[i].conn_id = 0xFFFFU;
            g_nodes[i].last_seen_ms = get_now_ms();
            disc_node = g_nodes[i].node_id;
            found = true;
            break;
        }
    }
    reg_unlock();

    if (found) {
        osal_printk("[NODE_REG] Node %u disconnected.\r\n", disc_node);
    }
}

void node_registry_on_ack(const remote_light_ack_packet_t *ack)
{
    if (ack == NULL) return;

    reg_lock();
    int idx = find_node_locked(ack->node_id);
    if (idx < 0) {
        idx = add_node_slot_locked(ack->node_id);
    }
    if (idx >= 0) {
        g_nodes[idx].online = true;
        g_nodes[idx].last_ack_seq = ack->cmd_seq;
        g_nodes[idx].led_state = ack->light_state;
        g_nodes[idx].last_seen_ms = get_now_ms();
    }
    reg_unlock();
}

void node_registry_on_status(const remote_node_status_packet_t *status)
{
    if (status == NULL) return;

    reg_lock();
    int idx = find_node_locked(status->node_id);
    if (idx < 0) {
        idx = add_node_slot_locked(status->node_id);
    }
    if (idx >= 0) {
        g_nodes[idx].online = (status->online != 0);
        g_nodes[idx].led_state = status->led_state;
        g_nodes[idx].last_ack_seq = status->last_cmd_seq;
        g_nodes[idx].rssi = status->rssi;
        g_nodes[idx].fault_flags = status->fault_flags;
        g_nodes[idx].last_seen_ms = get_now_ms();
        memcpy(&g_nodes[idx].last_status, status, sizeof(remote_node_status_packet_t));
    }
    reg_unlock();
}

bool node_registry_get_copy(uint16_t node_id, remote_node_info_t *out_info)
{
    if (out_info == NULL) return false;
    bool ok = false;

    reg_lock();
    int idx = find_node_locked(node_id);
    if (idx >= 0) {
        memcpy(out_info, &g_nodes[idx], sizeof(*out_info));
        ok = true;
    }
    reg_unlock();
    return ok;
}

uint8_t node_registry_snapshot(remote_node_info_t *out, uint8_t max_count)
{
    if (out == NULL || max_count == 0) return 0;

    uint8_t count = 0;
    reg_lock();
    for (uint8_t i = 0; i < g_node_count && count < max_count; i++) {
        if (g_nodes[i].online || g_nodes[i].last_seen_ms > 0) {
            memcpy(&out[count], &g_nodes[i], sizeof(remote_node_info_t));
            count++;
        }
    }
    reg_unlock();
    return count;
}
