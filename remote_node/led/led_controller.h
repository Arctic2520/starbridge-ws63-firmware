/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: LED controller for peripheral_LED.
 *              Non-blocking state machine that controls GPIO12
 *              based on received sequence commands.
 *              Runs in a dedicated OSAL task at ~5ms loop rate.
 */

#ifndef LED_CONTROLLER_H
#define LED_CONTROLLER_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * LED State Constants
 * ============================================================================ */
#define LED_STATE_OFF              0
#define LED_STATE_ON               1
#define LED_STATE_BLINKING         2

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize the LED controller.
 *        Configures GPIO12 as output LOW.
 */
void led_controller_init(void);

/**
 * @brief Start a LED blinking sequence.
 *        Configures the state machine parameters and transitions
 *        from IDLE to WAIT_START_DELAY or BLINK_ON.
 * @param cmd_seq         Command sequence number (for ACK tracking).
 * @param task_hash       Hash of task_id for association.
 * @param period_ms       LED blink period in milliseconds.
 * @param on_time_ms      LED on time per cycle in milliseconds.
 * @param duration_ms     Total duration (0 = until STOP).
 * @param start_delay_ms  Delay before starting in milliseconds.
 * @return true if parameters are valid and sequence was accepted.
 */
bool led_controller_start_sequence(uint32_t cmd_seq,
                                   uint32_t task_hash,
                                   uint32_t period_ms,
                                   uint16_t on_time_ms,
                                   uint32_t duration_ms,
                                   uint16_t start_delay_ms);

/**
 * @brief Stop the current LED sequence immediately.
 *        Sets GPIO12 LOW and returns to IDLE.
 */
void led_controller_stop_sequence(void);

/**
 * @brief Emergency off — immediately turn off LED and reset all state.
 */
void led_controller_emergency_off(void);

/**
 * @brief Web/manual override. Stops any active sequence and drives GPIO12
 *        continuously HIGH (on=true) or LOW (on=false). A later SLE command
 *        may take control again through the normal sequence API.
 */
void led_controller_set_manual(bool on);

/**
 * @brief Get the current LED state.
 * @return LED_STATE_OFF, LED_STATE_ON, or LED_STATE_BLINKING.
 */
uint8_t led_controller_get_state(void);

/**
 * @brief Get the last command sequence processed.
 * @return Command sequence number.
 */
uint32_t led_controller_get_last_cmd_seq(void);

/**
 * @brief The LED controller task.
 *        Runs the non-blocking state machine at ~5-10ms intervals.
 */
void *led_controller_task(const char *arg);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* LED_CONTROLLER_H */
