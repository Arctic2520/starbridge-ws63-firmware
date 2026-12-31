/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Hardware-independent sensor and system telemetry data types
 *              shared across master_controller, remote_node, and SLE packets.
 */

#ifndef SENSOR_TYPES_H
#define SENSOR_TYPES_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Fault Flags (unified bitmask across master_controller and remote_node)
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

/* Motion & control faults */
#define FAULT_IMU_SHOCK            (0x00001000U)
#define FAULT_IMU_TILT             (0x00002000U)
#define FAULT_REMOTE_LIGHT_BUSY    (0x00004000U)
#define FAULT_REMOTE_CMD_INVALID   (0x00008000U)
#define FAULT_LED_GPIO             (0x00010000U)
#define FAULT_INA3221              (0x00020000U)

/* ============================================================================
 * Communication State Constants
 * ============================================================================ */
#define SLE_STATE_OFF              0
#define SLE_STATE_ADVERTISING      1
#define SLE_STATE_CONNECTED        2
#define SLE_STATE_ERROR            3

#define WIFI_STATE_OFF             0
#define WIFI_STATE_AP_ACTIVE       1
#define WIFI_STATE_ERROR           2

/* ============================================================================
 * Sensor Status Structures
 * ============================================================================ */

typedef struct {
    bool valid;
    float dc_bus_v;           /* Master: CH1 DC input (V)   | Remote: CH1 Solar input (V) */
    float dc_current_a;       /* Master: CH1 DC input (A)   | Remote: CH1 Solar input (A) */
    float ups_bus_v;          /* Master: CH2 UPS input (V)  | Remote: CH2 Battery/VSYS (V) */
    float ups_current_a;      /* Master: CH2 UPS input (A)  | Remote: CH2 System total (A) */
    float sys3v3_v;           /* CH3: 3.3V system bus voltage (V) */
    float sys3v3_current_a;   /* CH3: 3.3V system current (A) */
    bool dc_present;
    bool ups_present;
    bool using_dc;
    bool using_ups;
} power_status_t;

typedef struct {
    float internal_temp_c;
    float internal_rh;
    float external_temp_c;
    float external_rh;
    bool internal_valid;
    bool external_valid;
    bool condensation_risk;
} env_status_t;

typedef struct {
    bool valid;
    int16_t acc_x_mg;
    int16_t acc_y_mg;
    int16_t acc_z_mg;
    int16_t gyro_x_mdps;
    int16_t gyro_y_mdps;
    int16_t gyro_z_mdps;
    bool motion_detected;
    bool shock_detected;
} imu_status_t;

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

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_TYPES_H */
