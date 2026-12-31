/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Unified sensor manager — periodic sensor polling, thread-safe
 *              telemetry snapshots, and fault flag management.
 */

#ifndef SENSOR_MANAGER_H
#define SENSOR_MANAGER_H

#include <stdint.h>
#include <stdbool.h>
#include "sensor_types.h"
#include "ina3221.h"
#include "sht40.h"
#include "bmi270_port.h"

#ifdef __cplusplus
extern "C" {
#endif

void sensor_manager_init(void);

/**
 * @brief Thread-safe value copy of the latest system telemetry snapshot.
 */
bool sensor_manager_get_status_snapshot(system_status_t *out_status);

/**
 * @brief Legacy pointer accessor retained for backward compatibility.
 *        Prefer sensor_manager_get_status_snapshot() across tasks.
 */
const system_status_t *sensor_manager_get_status(void);

void sensor_manager_set_fault(uint32_t fault_bit);
void sensor_manager_clear_fault(uint32_t fault_bit);
uint32_t sensor_manager_get_faults(void);

void sensor_manager_update_last_cmd(uint32_t cmd_seq, uint8_t cmd_type);
void sensor_manager_update_remote_light_state(uint8_t state);
void sensor_manager_update_remote_ack_seq(uint32_t ack_seq);
void sensor_manager_update_sle_state(uint8_t state);
void sensor_manager_update_wifi_state(uint8_t state);

void *sensor_manager_task(const char *arg);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_MANAGER_H */
