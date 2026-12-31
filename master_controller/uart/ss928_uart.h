/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SS928 UART2 JSON Line communication module.
 */

#ifndef SS928_UART_H
#define SS928_UART_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool ss928_uart_init(void);
void *ss928_uart_rx_task(const char *arg);
void *ss928_uart_status_task(const char *arg);

bool ss928_uart_send_line(const char *json_line);
bool ss928_uart_send_ack(const char *task_id, uint32_t ack_for_seq,
                         const char *ack_for, const char *status);
bool ss928_uart_send_error(const char *task_id, const char *error_code,
                           const char *message);
bool ss928_uart_send_sequence_event(const char *task_id, const char *event,
                                    uint16_t node_id, uint32_t cmd_seq,
                                    bool ack, uint8_t led_state);

/**
 * @brief Non-blocking enqueue of a sequence_event from callback context
 *        (such as SLE SSAP write callback) to avoid blocking the radio stack.
 */
void ss928_uart_enqueue_sequence_event(const char *task_id, const char *event,
                                       uint16_t node_id, uint32_t cmd_seq,
                                       bool ack, uint8_t led_state);

bool ss928_uart_send_status_report(void);

#ifdef __cplusplus
}
#endif

#endif /* SS928_UART_H */
