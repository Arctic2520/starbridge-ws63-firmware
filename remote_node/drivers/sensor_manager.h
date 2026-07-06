/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Sensor manager for peripheral_LED (simplified).
 *              Manages periodic sensor readings and system status.
 *              No WiFi, no external SHT40, no GNSS/timebase dependency.
 */

#ifndef SENSOR_MANAGER_H
#define SENSOR_MANAGER_H

#include <stdint.h>
#include <stdbool.h>
#include "ina3221.h"
#include "sht40.h"
#include "bmi270_port.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Fault Flags
 * ============================================================================ */
#define FAULT_NONE                 (0x00000000U)
#define FAULT_SLE_DISCONNECTED     (0x00000004U)
#define FAULT_SLE_REMOTE_NO_ACK    (0x00000008U)
#define FAULT_DC_LOW               (0x00000010U)
#define FAULT_UPS_LOW              (0x00000020U)
#define FAULT_SYS3V3_LOW           (0x00000040U)
#define FAULT_POWER_OVER_CURRENT   (0x00000080U)
#define FAULT_INA3221              (0x00020000U)
#define FAULT_SHT40_INTERNAL       (0x00000100U)
#define FAULT_BMI270               (0x00000400U)
#define FAULT_CONDENSATION_RISK    (0x00000800U)
#define FAULT_LED_GPIO             (0x00010000U)

/* ============================================================================
 * State Constants
 * ============================================================================ */
#define SLE_STATE_OFF             0
#define SLE_STATE_ADVERTISING     1
#define SLE_STATE_CONNECTED       2
#define SLE_STATE_ERROR           3
#define WIFI_STATE_OFF            0
#define WIFI_STATE_AP_ACTIVE      1
#define WIFI_STATE_ERROR          2

/* ============================================================================
 * Global System Status
 * ============================================================================ */
typedef struct {
    uint32_t uptime_ms;
    power_status_t power;
    env_status_t env;
    imu_status_t imu;

    uint32_t last_cmd_seq;
    uint8_t last_cmd_type;
    uint8_t remote_light_state;
    uint32_t remote_last_ack_seq;

    uint8_t sle_state;
    uint8_t wifi_state;

    uint32_t fault_flags;
} system_status_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

void sensor_manager_init(void);
system_status_t *sensor_manager_get_status(void);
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
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SENSOR_MANAGER_H */

