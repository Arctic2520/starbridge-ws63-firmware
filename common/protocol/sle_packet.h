/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SparkLink Low Energy (SLE) binary frame definitions, builders,
 *              and CRC16-CCITT validators shared by master_controller & remote_node.
 *              Hardware-independent: does not include OSAL or driver headers.
 */

#ifndef SLE_PACKET_H
#define SLE_PACKET_H

#include <stdint.h>
#include <stdbool.h>
#include "../drivers/sensor_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Packet Definitions
 * ============================================================================ */

#define SLE_PKT_MAGIC                 0x53475359U /* "SGSY" */
#define SLE_PKT_VERSION               1U
#define SLE_PKT_HEADER_SIZE           8U

#define SLE_PACKET_TYPE_STATUS        0x01U
#define SLE_PACKET_TYPE_ALERT         0x02U
#define SLE_PACKET_TYPE_REMOTE_CMD    0x03U
#define SLE_PACKET_TYPE_REMOTE_ACK    0x04U
#define SLE_PACKET_TYPE_USER_CMD      0x05U
#define SLE_PACKET_TYPE_LED_SEQ_CMD   0x06U
#define SLE_PACKET_TYPE_REMOTE_STATUS 0x07U

/* Broadcast target */
#define SLE_TARGET_BROADCAST          0xFFFFU

/* CRC16 polynomial (CCITT-FALSE, init 0xFFFF) */
#define SLE_CRC16_POLY                0x1021U

/* Remote light modes */
typedef enum {
    REMOTE_LIGHT_MODE_OFF = 0,
    REMOTE_LIGHT_MODE_ON = 1,
    REMOTE_LIGHT_MODE_BLINK = 2,
    REMOTE_LIGHT_MODE_BURST = 3,
} remote_light_mode_t;

/* Remote ACK result codes */
#define REMOTE_ACK_OK                 0U
#define REMOTE_ACK_CRC_ERROR          1U
#define REMOTE_ACK_PARAM_INVALID      2U
#define REMOTE_ACK_BUSY               3U
#define REMOTE_ACK_UNSUPPORTED        4U

/* LED sequence command types */
typedef enum {
    LED_SEQ_CMD_STOP  = 0,
    LED_SEQ_CMD_START = 1,
    LED_SEQ_CMD_OFF   = 2,
} led_sequence_cmd_type_t;

/* ============================================================================
 * Wire Packet Structures (packed, little-endian on WS63 RISC-V)
 * ============================================================================ */

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t packet_type;
    uint16_t length;

    uint32_t seq;
    uint32_t uptime_ms;

    /* Environment data */
    int16_t internal_temp_c_x100;
    uint16_t internal_rh_x100;
    int16_t external_temp_c_x100;
    uint16_t external_rh_x100;

    /* Power data */
    uint16_t dc_mv;
    int16_t dc_ma;
    uint16_t ups_mv;
    int16_t ups_ma;
    uint16_t sys3v3_mv;
    int16_t sys3v3_ma;

    /* IMU data */
    int16_t acc_x_mg;
    int16_t acc_y_mg;
    int16_t acc_z_mg;
    int16_t gyro_x_mdps;
    int16_t gyro_y_mdps;
    int16_t gyro_z_mdps;

    uint8_t imu_valid;
    uint8_t internal_sht_valid;
    uint8_t external_sht_valid;

    uint8_t wifi_state;
    uint8_t sle_state;
    uint8_t remote_light_state;
    uint32_t last_cmd_seq;
    uint32_t remote_last_ack_seq;

    uint32_t fault_flags;
    uint16_t crc16;
} main_status_packet_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t packet_type;
    uint16_t length;

    uint32_t cmd_seq;
    uint16_t target_node_id;

    uint8_t mode;
    uint16_t freq_hz;
    uint16_t on_time_ms;
    uint32_t duration_ms;
    uint16_t start_delay_ms;

    uint16_t repeat_count;
    uint8_t duty_percent;
    uint8_t reserved;

    uint16_t crc16;
} remote_light_cmd_packet_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t packet_type;
    uint16_t length;

    uint32_t cmd_seq;
    uint16_t node_id;
    uint8_t result;
    uint8_t light_state;
    uint32_t timestamp_ms;

    uint16_t crc16;
} remote_light_ack_packet_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t packet_type;
    uint16_t length;

    uint32_t cmd_seq;
    uint32_t task_hash;
    uint16_t target_node_id;
    uint8_t cmd;

    uint32_t period_ms;
    uint16_t on_time_ms;
    uint32_t duration_ms;
    uint16_t start_delay_ms;

    uint8_t extraction_mode;
    uint8_t reserved[3];

    uint16_t crc16;
} led_sequence_cmd_packet_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t packet_type;
    uint16_t length;

    uint32_t seq;
    uint16_t node_id;
    uint8_t online;
    uint8_t led_state;
    uint32_t last_cmd_seq;
    uint32_t uptime_ms;

    /* INA3221 power (mV / mA) */
    uint16_t solar_mv;
    int16_t solar_ma;
    uint16_t battery_mv;
    int16_t system_ma;
    uint16_t sys3v3_mv;
    int16_t sys3v3_ma;

    /* SHT40 */
    int16_t board_temp_c_x100;
    uint16_t board_rh_x100;

    /* BMI270 */
    int16_t acc_x_mg;
    int16_t acc_y_mg;
    int16_t acc_z_mg;
    int16_t gyro_x_mdps;
    int16_t gyro_y_mdps;
    int16_t gyro_z_mdps;
    uint8_t imu_valid;

    /* BQ24650 */
    uint8_t chg_stat1_level;
    uint8_t chg_stat2_level;
    uint8_t charger_disable_cmd;
    uint8_t charger_state;

    int8_t rssi;
    uint32_t fault_flags;

    uint16_t crc16;
} remote_node_status_packet_t;

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(sizeof(main_status_packet_t) == 68, "main_status_packet_t wire size changed");
_Static_assert(sizeof(remote_light_cmd_packet_t) == 31, "remote_light_cmd_packet_t wire size changed");
_Static_assert(sizeof(remote_light_ack_packet_t) == 22, "remote_light_ack_packet_t wire size changed");
_Static_assert(sizeof(led_sequence_cmd_packet_t) == 37, "led_sequence_cmd_packet_t wire size changed");
_Static_assert(sizeof(remote_node_status_packet_t) == 64, "remote_node_status_packet_t wire size changed");
#endif

/* ============================================================================
 * API Functions
 * ============================================================================ */

uint16_t sle_calc_crc16(uint16_t crc_start, const uint8_t *buf, uint32_t length);

void sle_packet_build_status(main_status_packet_t *pkt, uint32_t seq,
                             const system_status_t *status);

void sle_packet_build_alert(main_status_packet_t *pkt, uint32_t fault_flags,
                            const system_status_t *status);

void sle_packet_build_remote_light_cmd(remote_light_cmd_packet_t *pkt,
                                       uint32_t cmd_seq,
                                       uint16_t target_node_id,
                                       uint8_t mode,
                                       uint16_t freq_hz,
                                       uint16_t on_time_ms,
                                       uint32_t duration_ms,
                                       uint16_t start_delay_ms,
                                       uint16_t repeat_count,
                                       uint8_t duty_percent);

void sle_packet_build_led_sequence_cmd(led_sequence_cmd_packet_t *pkt,
                                       uint32_t cmd_seq,
                                       uint32_t task_hash,
                                       uint16_t target_node_id,
                                       uint8_t cmd,
                                       uint32_t period_ms,
                                       uint16_t on_time_ms,
                                       uint32_t duration_ms,
                                       uint16_t start_delay_ms,
                                       uint8_t extraction_mode);

bool sle_packet_validate_crc(const main_status_packet_t *pkt);
bool sle_packet_validate_remote_light_cmd(const remote_light_cmd_packet_t *pkt);
bool sle_packet_validate_led_sequence_cmd(const led_sequence_cmd_packet_t *pkt);
bool sle_packet_validate_remote_status(const remote_node_status_packet_t *pkt);
bool sle_packet_validate_remote_ack(const remote_light_ack_packet_t *pkt);

#ifdef __cplusplus
}
#endif

#endif /* SLE_PACKET_H */
