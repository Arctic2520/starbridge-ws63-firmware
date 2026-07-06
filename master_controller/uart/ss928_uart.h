/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SS928 UART2 communication module.
 *              JSON Line protocol over UART2 at the configured baud rate, 8N1.
 *              RX task reads byte-by-byte, assembles lines,
 *              dispatches to protocol parser.
 *              TX helpers build and send JSON lines to SS928.
 */

#ifndef SS928_UART_H
#define SS928_UART_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize UART2 for SS928 communication.
 *        Configures the selected baud rate with 8N1 and no flow control.
 * @return true on success.
 */
bool ss928_uart_init(void);

/**
 * @brief UART2 RX task.
 *        Reads bytes, assembles JSON lines (delimited by \n),
 *        strips \r, enforces 1024-byte max line length,
 *        dispatches complete lines to ss928_protocol_handle_line().
 */
void *ss928_uart_rx_task(const char *arg);

/**
 * @brief Periodic status report task.
 *        Sends status_report to SS928 every 5 seconds.
 */
void *ss928_uart_status_task(const char *arg);

/**
 * @brief Send a null-terminated JSON line via UART2.
 *        Appends \n automatically.
 * @param json_line  Null-terminated JSON string to send.
 * @return true on success.
 */
bool ss928_uart_send_line(const char *json_line);

/**
 * @brief Send an ACK JSON line to SS928.
 * @param task_id      Current task ID.
 * @param ack_for_seq  Sequence number being acknowledged.
 * @param ack_for      Message type being acknowledged (e.g. "sequence_start").
 * @param status       Status string (e.g. "received").
 * @return true on success.
 */
bool ss928_uart_send_ack(const char *task_id, uint32_t ack_for_seq,
                         const char *ack_for, const char *status);

/**
 * @brief Send an error JSON line to SS928.
 * @param task_id    Current task ID (may be empty string).
 * @param error_code Error code string.
 * @param message    Human-readable error message.
 * @return true on success.
 */
bool ss928_uart_send_error(const char *task_id, const char *error_code,
                           const char *message);

/**
 * @brief Send a sequence_event JSON line to SS928.
 * @param task_id    Current task ID.
 * @param event      Event type (e.g. "remote_led_ack").
 * @param node_id    Remote node ID.
 * @param cmd_seq    Command sequence that triggered this event.
 * @param ack        Whether the remote node ACK'd successfully.
 * @param led_state  Current LED state (0=off, 1=on, 2=blinking).
 * @return true on success.
 */
bool ss928_uart_send_sequence_event(const char *task_id, const char *event,
                                    uint16_t node_id, uint32_t cmd_seq,
                                    bool ack, uint8_t led_state);

/**
 * @brief Build and send a full status_report JSON line to SS928.
 *        Includes master telemetry and remote node snapshots.
 * @return true on success.
 */
bool ss928_uart_send_status_report(void);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SS928_UART_H */
