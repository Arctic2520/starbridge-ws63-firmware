/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE main controller header.
 *              Manages SLE server, SSAP service, and periodic data sending.
 *              Connection-oriented 1-to-1 mode for remote light control.
 */

#ifndef SLE_MAIN_CONTROLLER_H
#define SLE_MAIN_CONTROLLER_H

#include <stdint.h>
#include <stdbool.h>
#include "sle_packet.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * SLE Service UUID Definitions
 * ============================================================================ */

#define SLE_SERVICE_UUID_16        0x060B
#define SLE_SERVICE_UUID           {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80, \
                                    0x00, 0x10, 0x00, 0x00, 0x0B, 0x06, 0x00, 0x00}

/* SSAP property UUID */
#define SLE_PROPERTY_UUID_STATUS   0x2A1C

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize the SLE main controller.
 *        Registers SLE stack callbacks, creates SSAP service, starts advertising.
 */
void sle_main_controller_init(void);

/**
 * @brief Check if SLE is connected to at least one client.
 */
bool sle_is_connected(void);

/**
 * @brief Check if a remote light node is connected (1-to-1).
 */
bool sle_is_remote_connected(void);

/**
 * @brief Get the remote light node connection ID, or 0xFFFF if not connected.
 */
uint16_t sle_get_remote_conn_id(void);

/**
 * @brief Send a packet to connected clients via SSAP notify.
 * @param pkt Pointer to the packet to send.
 * @param len Packet length in bytes.
 * @return true if sent successfully.
 */
bool sle_send_packet(const uint8_t *pkt, uint16_t len);

/**
 * @brief Send a packet to a specific node by node_id.
 *        In single-connection mode, delegates to sle_send_packet().
 * @param node_id  Target node ID.
 * @param pkt      Packet data.
 * @param len      Packet length.
 * @return true if sent.
 */
bool sle_send_packet_to_node(uint16_t node_id, const uint8_t *pkt, uint16_t len);

/**
 * @brief Broadcast a packet to all connected nodes.
 *        In single-connection mode, delegates to sle_send_packet().
 * @param pkt  Packet data.
 * @param len  Packet length.
 * @return true if sent.
 */
bool sle_broadcast_packet(const uint8_t *pkt, uint16_t len);

/**
 * @brief The SLE data sending task.
 *        Periodically builds and sends status packets.
 */
void *sle_task(const char *arg);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SLE_MAIN_CONTROLLER_H */
