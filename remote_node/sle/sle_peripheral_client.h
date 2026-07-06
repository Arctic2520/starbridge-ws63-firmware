/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE peripheral client for peripheral_LED.
 *              Connects to total_control SLE server, receives LED sequence
 *              commands, sends ACK and periodic remote status.
 */

#ifndef SLE_PERIPHERAL_CLIENT_H
#define SLE_PERIPHERAL_CLIENT_H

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
 * @brief Initialize the SLE peripheral client.
 *        Enables SLE stack, starts seeking for TOTAL_CTRL server.
 */
void sle_peripheral_client_init(void);

/**
 * @brief Check if connected to the total_control server.
 */
bool sle_peripheral_is_connected(void);

/**
 * @brief Send a light ACK packet back to the server.
 * @param node_id      Local node ID.
 * @param cmd_seq      Command sequence being acknowledged.
 * @param result       ACK result code (REMOTE_ACK_OK, etc.).
 * @param light_state  Current LED state (0=off, 1=on, 2=blinking).
 * @return true if sent.
 */
bool sle_peripheral_send_ack(uint16_t node_id, uint32_t cmd_seq,
                             uint8_t result, uint8_t light_state);

/**
 * @brief Send a remote node status packet to the server.
 * @param status  Pointer to the status packet.
 * @return true if sent.
 */
bool sle_peripheral_send_status(const remote_node_status_packet_t *status);

/**
 * @brief The SLE client task.
 *        Maintains connection, processes incoming notifications.
 */
void *sle_client_task(const char *arg);

/**
 * @brief The remote status sender task.
 *        Periodically builds and sends remote_node_status_packet_t.
 */
void *sle_remote_status_task(const char *arg);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SLE_PERIPHERAL_CLIENT_H */
