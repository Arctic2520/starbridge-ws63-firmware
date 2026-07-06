/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE data packet builder for total_control.
 *              - Main status packet (no UTC/PPS/timebase fields)
 *              - Remote light command packet
 *              - Remote light ACK packet
 */

#ifndef SLE_PACKET_H
#define SLE_PACKET_H

#include <stdint.h>
#include <stdbool.h>
#include "../drivers/sensor_manager.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Packet Definitions
 * ============================================================================ */

#define SLE_PKT_MAGIC               0x53475359  /* "SGSY" */
#define SLE_PKT_VERSION             1

#define SLE_PACKET_TYPE_STATUS      0x01
#define SLE_PACKET_TYPE_ALERT       0x02
#define SLE_PACKET_TYPE_REMOTE_CMD  0x03
#define SLE_PACKET_TYPE_REMOTE_ACK  0x04
#define SLE_PACKET_TYPE_USER_CMD    0x05
#define SLE_PACKET_TYPE_LED_SEQ_CMD 0x06
#define SLE_PACKET_TYPE_REMOTE_STATUS 0x07

/* Broadcast target */
#define SLE_TARGET_BROADCAST        0xFFFF

/* CRC16 polynomial (CCITT) */
#define SLE_CRC16_POLY              0x1021

/* Remote light modes */
typedef enum {
    REMOTE_LIGHT_MODE_OFF = 0,
    REMOTE_LIGHT_MODE_ON = 1,
    REMOTE_LIGHT_MODE_BLINK = 2,
    REMOTE_LIGHT_MODE_BURST = 3,
} remote_light_mode_t;

/* Remote ACK result codes */
#define REMOTE_ACK_OK               0
#define REMOTE_ACK_CRC_ERROR        1
#define REMOTE_ACK_PARAM_INVALID    2
#define REMOTE_ACK_BUSY             3
#define REMOTE_ACK_UNSUPPORTED      4

/* LED sequence command types */
typedef enum {
    LED_SEQ_CMD_STOP  = 0,
    LED_SEQ_CMD_START = 1,
    LED_SEQ_CMD_OFF   = 2,
} led_sequence_cmd_type_t;

/* ============================================================================
 * Main Status Packet (packed) — full telemetry, no UTC/PPS/timebase
 * ============================================================================ */
typedef struct __attribute__((packed)) {
    uint32_t magic;                    /* Magic number 0x53475359 */
    uint8_t version;                   /* Protocol version */
    uint8_t packet_type;               /* Packet type */
    uint16_t length;                   /* Payload length (excluding header) */

    uint32_t seq;                      /* Packet sequence number */
    uint32_t uptime_ms;                /* System uptime in milliseconds */

    /* Environment data */
    int16_t internal_temp_c_x100;      /* Internal temperature (C) * 100 */
    uint16_t internal_rh_x100;         /* Internal humidity (%) * 100 */
    int16_t external_temp_c_x100;      /* External temperature (C) * 100 */
    uint16_t external_rh_x100;         /* External humidity (%) * 100 */

    /* Power data */
    uint16_t dc_mv;                    /* DC bus voltage (mV) */
    int16_t dc_ma;                     /* DC current (mA) */
    uint16_t ups_mv;                   /* UPS bus voltage (mV) */
    int16_t ups_ma;                    /* UPS current (mA) */
    uint16_t sys3v3_mv;                /* 3.3V system voltage (mV) */
    int16_t sys3v3_ma;                 /* 3.3V system current (mA) */

    /* IMU data */
    int16_t acc_x_mg;                  /* Accel X (milli-g) */
    int16_t acc_y_mg;                  /* Accel Y (milli-g) */
    int16_t acc_z_mg;                  /* Accel Z (milli-g) */
    int16_t gyro_x_mdps;               /* Gyro X (milli-dps) */
    int16_t gyro_y_mdps;               /* Gyro Y (milli-dps) */
    int16_t gyro_z_mdps;               /* Gyro Z (milli-dps) */

    uint8_t imu_valid;                 /* BMI270 data valid flag */
    uint8_t internal_sht_valid;        /* Internal SHT40 data valid */
    uint8_t external_sht_valid;        /* External SHT40 data valid */

    uint8_t wifi_state;                /* WiFi connection state */
    uint8_t sle_state;                 /* SLE connection state */
    uint8_t remote_light_state;        /* Remote light node state */
    uint32_t last_cmd_seq;             /* Last command sequence sent */
    uint32_t remote_last_ack_seq;      /* Last ACK sequence received */

    uint32_t fault_flags;              /* Fault flags */
    uint16_t crc16;                    /* CRC16 of preceding bytes */
} main_status_packet_t;

/* ============================================================================
 * Remote Light Command Packet (packed)
 * ============================================================================ */
typedef struct __attribute__((packed)) {
    uint32_t magic;                    /* Magic number 0x53475359 */
    uint8_t version;                   /* Protocol version */
    uint8_t packet_type;               /* Packet type = REMOTE_CMD */
    uint16_t length;                   /* Payload length */

    uint32_t cmd_seq;                  /* Command sequence number */
    uint16_t target_node_id;           /* Target remote node ID */

    uint8_t mode;                      /* remote_light_mode_t */
    uint16_t freq_hz;                  /* Blink frequency (Hz) */
    uint16_t on_time_ms;               /* ON time per cycle (ms) */
    uint32_t duration_ms;              /* Total duration (ms) */
    uint16_t start_delay_ms;           /* Start delay (ms) */

    uint16_t repeat_count;             /* Repeat count for BURST mode */
    uint8_t duty_percent;              /* Duty cycle percent (1-99) */
    uint8_t reserved;                  /* Reserved, set to 0 */

    uint16_t crc16;                    /* CRC16 of preceding bytes */
} remote_light_cmd_packet_t;

/* ============================================================================
 * Remote Light ACK Packet (packed)
 * ============================================================================ */
typedef struct __attribute__((packed)) {
    uint32_t magic;                    /* Magic number 0x53475359 */
    uint8_t version;                   /* Protocol version */
    uint8_t packet_type;               /* Packet type = REMOTE_ACK */
    uint16_t length;                   /* Payload length */

    uint32_t cmd_seq;                  /* Echoed command sequence */
    uint16_t node_id;                  /* Responding node ID */
    uint8_t result;                    /* ACK result code */
    uint8_t light_state;               /* Current light state */
    uint32_t timestamp_ms;             /* Remote uptime timestamp */

    uint16_t crc16;                    /* CRC16 of preceding bytes */
} remote_light_ack_packet_t;

/* ============================================================================
 * LED Sequence Command Packet (packed) — formal sequence start/stop
 * ============================================================================ */
typedef struct __attribute__((packed)) {
    uint32_t magic;                    /* Magic number 0x53475359 */
    uint8_t version;                   /* Protocol version */
    uint8_t packet_type;               /* Packet type = LED_SEQ_CMD */
    uint16_t length;                   /* Payload length */

    uint32_t cmd_seq;                  /* Command sequence number */
    uint32_t task_hash;                /* Hash of task_id for association */
    uint16_t target_node_id;           /* 1,2,3... ; 0xFFFF = broadcast */
    uint8_t cmd;                       /* led_sequence_cmd_type_t */

    uint32_t period_ms;                /* LED blink period, from led_period_ms */
    uint16_t on_time_ms;               /* ON time per cycle */
    uint32_t duration_ms;              /* Total duration, 0 = until STOP */
    uint16_t start_delay_ms;           /* Delay before starting */

    uint8_t extraction_mode;           /* 0=corner, 1=spot (pass-through) */
    uint8_t reserved[3];

    uint16_t crc16;                    /* CRC16 of preceding bytes */
} led_sequence_cmd_packet_t;

/* ============================================================================
 * Remote Node Status Packet (packed) — peripheral→master telemetry
 * ============================================================================ */
typedef struct __attribute__((packed)) {
    uint32_t magic;                    /* Magic number 0x53475359 */
    uint8_t version;                   /* Protocol version */
    uint8_t packet_type;               /* Packet type = REMOTE_STATUS */
    uint16_t length;                   /* Payload length */

    uint32_t seq;                      /* Status sequence number */
    uint16_t node_id;                  /* Responding node ID */
    uint8_t online;                    /* 1 = online */
    uint8_t led_state;                 /* 0=off, 1=on, 2=blinking */
    uint32_t last_cmd_seq;             /* Last command sequence processed */
    uint32_t uptime_ms;                /* System uptime in milliseconds */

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
    uint8_t charger_state;             /* 0=unknown,1=charging,2=full,3=fault,4=standby */

    int8_t rssi;
    uint32_t fault_flags;

    uint16_t crc16;                    /* CRC16 of preceding bytes */
} remote_node_status_packet_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Build a full status packet from the global system status.
 * @param pkt     Output packet buffer.
 * @param seq     Packet sequence number.
 * @param status  Current system status.
 */
void sle_packet_build_status(main_status_packet_t *pkt, uint32_t seq,
                             const system_status_t *status);

/**
 * @brief Build an alert packet for immediate fault reporting.
 * @param pkt        Output packet buffer.
 * @param fault_flags Current fault flags.
 */
void sle_packet_build_alert(main_status_packet_t *pkt, uint32_t fault_flags);

/**
 * @brief Build a remote light command packet.
 */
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

/**
 * @brief Calculate CRC16 on a buffer.
 * @param crc_start Initial CRC value (usually 0xFFFF).
 * @param buf       Data buffer.
 * @param length    Data length in bytes.
 * @return CRC16 value.
 */
uint16_t sle_calc_crc16(uint16_t crc_start, const uint8_t *buf, uint32_t length);

/**
 * @brief Validate a received packet's CRC.
 * @param pkt Packet to validate.
 * @return true if CRC is valid.
 */
bool sle_packet_validate_crc(const main_status_packet_t *pkt);

/**
 * @brief Build a LED sequence command packet.
 */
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

/**
 * @brief Validate a received LED sequence command packet's CRC and header.
 */
bool sle_packet_validate_led_sequence_cmd(const led_sequence_cmd_packet_t *pkt);

/**
 * @brief Validate a received remote status packet's CRC and header.
 */
bool sle_packet_validate_remote_status(const remote_node_status_packet_t *pkt);

/**
 * @brief Validate a received remote ACK packet's CRC and header.
 */
bool sle_packet_validate_remote_ack(const remote_light_ack_packet_t *pkt);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SLE_PACKET_H */
