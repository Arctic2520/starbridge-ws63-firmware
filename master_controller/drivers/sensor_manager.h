/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Sensor manager - periodic sensor reading task.
 *              Orchestrates INA3221, SHT40, and BMI270 readings.
 *              GNSS/timebase have been removed; no UTC/PPS dependency.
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

/* Communication / remote node faults */
#define FAULT_WIFI_DISCONNECTED    (0x00000001U)
#define FAULT_WIFI_SERVER_ERROR    (0x00000002U)
#define FAULT_SLE_DISCONNECTED     (0x00000004U)
#define FAULT_SLE_REMOTE_NO_ACK    (0x00000008U)

/* Power faults */
#define FAULT_DC_LOW               (0x00000010U)
#define FAULT_UPS_LOW              (0x00000020U)
#define FAULT_SYS3V3_LOW           (0x00000040U)
#define FAULT_POWER_OVER_CURRENT   (0x00000080U)

/* Sensor faults */
#define FAULT_SHT40_INTERNAL       (0x00000100U)
#define FAULT_SHT40_EXTERNAL       (0x00000200U)
#define FAULT_BMI270               (0x00000400U)
#define FAULT_CONDENSATION_RISK    (0x00000800U)

/* IMU faults */
#define FAULT_IMU_SHOCK            (0x00001000U)
#define FAULT_IMU_TILT             (0x00002000U)
#define FAULT_REMOTE_LIGHT_BUSY    (0x00004000U)
#define FAULT_REMOTE_CMD_INVALID   (0x00008000U)

/* ============================================================================
 * Communication State Constants
 * ============================================================================ */

/* SLE connection state */
#define SLE_STATE_OFF             0   /* SLE stack not enabled */
#define SLE_STATE_ADVERTISING     1   /* Advertising, no connection */
#define SLE_STATE_CONNECTED       2   /* Connected to remote node */
#define SLE_STATE_ERROR           3   /* SLE error state */

/* WiFi state */
#define WIFI_STATE_OFF            0   /* WiFi not initialized */
#define WIFI_STATE_AP_ACTIVE      1   /* SoftAP active */
#define WIFI_STATE_ERROR          2   /* WiFi error */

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

    uint8_t sle_state;             /* SLE connection state */
    uint8_t wifi_state;            /* WiFi SoftAP state */

    uint32_t fault_flags;
} system_status_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize the sensor manager.
 */
void sensor_manager_init(void);

/**
 * @brief Get pointer to the global system status.
 */
system_status_t *sensor_manager_get_status(void);

/**
 * @brief Set/clear fault flags.
 */
void sensor_manager_set_fault(uint32_t fault_bit);
void sensor_manager_clear_fault(uint32_t fault_bit);
uint32_t sensor_manager_get_faults(void);

/**
 * @brief Update last command info after sending a remote command.
 */
void sensor_manager_update_last_cmd(uint32_t cmd_seq, uint8_t cmd_type);

/**
 * @brief Update remote light node state.
 */
void sensor_manager_update_remote_light_state(uint8_t state);

/**
 * @brief Update remote last ACK sequence.
 */
void sensor_manager_update_remote_ack_seq(uint32_t ack_seq);

/**
 * @brief Update SLE connection state.
 */
void sensor_manager_update_sle_state(uint8_t state);

/**
 * @brief Update WiFi SoftAP state.
 */
void sensor_manager_update_wifi_state(uint8_t state);

/**
 * @brief The sensor manager task.
 *        Periodically reads all sensors and updates system status.
 */
void *sensor_manager_task(const char *arg);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SENSOR_MANAGER_H */
