/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Thread-safe, zero-drift infrared LED controller header.
 */

#ifndef LED_CONTROLLER_H
#define LED_CONTROLLER_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LED_STATE_OFF              0
#define LED_STATE_ON               1
#define LED_STATE_BLINKING         2

void led_controller_init(void);

bool led_controller_start_sequence(uint32_t cmd_seq,
                                   uint32_t task_hash,
                                   uint32_t period_ms,
                                   uint16_t on_time_ms,
                                   uint32_t duration_ms,
                                   uint16_t start_delay_ms);

void led_controller_stop_sequence(void);
void led_controller_emergency_off(void);
void led_controller_set_manual(bool on);
uint8_t led_controller_get_state(void);
uint32_t led_controller_get_last_cmd_seq(void);
void *led_controller_task(const char *arg);

#ifdef __cplusplus
}
#endif

#endif /* LED_CONTROLLER_H */
