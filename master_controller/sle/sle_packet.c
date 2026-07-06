/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE data packet builder for total_control status/alert/command packets.
 *              No timebase dependency. Uptime derived from system_status_t.
 */

#include <string.h>
#include "sle_packet.h"
#include "../drivers/sensor_manager.h"

/* ============================================================================
 * CRC16 Implementation
 * ============================================================================ */

uint16_t sle_calc_crc16(uint16_t crc_start, const uint8_t *buf, uint32_t length)
{
    /* CRC-16-CCITT (polynomial 0x1021) */
    uint16_t crc = crc_start;

    for (uint32_t i = 0; i < length; i++) {
        crc ^= (uint16_t)buf[i] << 8;
        for (uint8_t b = 0; b < 8; b++) {
            if (crc & 0x8000) {
                crc = (uint16_t)((crc << 1) ^ SLE_CRC16_POLY);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

bool sle_packet_validate_crc(const main_status_packet_t *pkt)
{
    if (pkt == NULL) return false;

    /* Calculate CRC over all bytes before the CRC field */
    uint32_t len = sizeof(main_status_packet_t) - sizeof(uint16_t);
    uint16_t calc_crc = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, len);

    return (calc_crc == pkt->crc16);
}

/* ============================================================================
 * Packet Builders
 * ============================================================================ */

void sle_packet_build_status(main_status_packet_t *pkt, uint32_t seq,
                              const system_status_t *status)
{
    if (pkt == NULL || status == NULL) {
        return;
    }
    memset(pkt, 0, sizeof(*pkt));

    /* Header */
    pkt->magic = SLE_PKT_MAGIC;
    pkt->version = SLE_PKT_VERSION;
    pkt->packet_type = SLE_PACKET_TYPE_STATUS;
    pkt->length = sizeof(main_status_packet_t) -
                  sizeof(pkt->magic) - sizeof(pkt->version) -
                  sizeof(pkt->packet_type) - sizeof(pkt->length);

    /* Sequence and uptime */
    pkt->seq = seq;
    pkt->uptime_ms = status->uptime_ms;

    /* Environment data */
    pkt->internal_temp_c_x100 = (int16_t)(status->env.internal_temp_c * 100.0f);
    pkt->internal_rh_x100 = (uint16_t)(status->env.internal_rh * 100.0f);
    pkt->external_temp_c_x100 = (int16_t)(status->env.external_temp_c * 100.0f);
    pkt->external_rh_x100 = (uint16_t)(status->env.external_rh * 100.0f);

    /* Power data (convert to mV/mA integers) */
    pkt->dc_mv = (uint16_t)(status->power.dc_bus_v * 1000.0f);
    pkt->dc_ma = (int16_t)(status->power.dc_current_a * 1000.0f);
    pkt->ups_mv = (uint16_t)(status->power.ups_bus_v * 1000.0f);
    pkt->ups_ma = (int16_t)(status->power.ups_current_a * 1000.0f);
    pkt->sys3v3_mv = (uint16_t)(status->power.sys3v3_v * 1000.0f);
    pkt->sys3v3_ma = (int16_t)(status->power.sys3v3_current_a * 1000.0f);

    /* IMU data */
    pkt->acc_x_mg = status->imu.acc_x_mg;
    pkt->acc_y_mg = status->imu.acc_y_mg;
    pkt->acc_z_mg = status->imu.acc_z_mg;
    pkt->gyro_x_mdps = status->imu.gyro_x_mdps;
    pkt->gyro_y_mdps = status->imu.gyro_y_mdps;
    pkt->gyro_z_mdps = status->imu.gyro_z_mdps;
    pkt->imu_valid = status->imu.valid ? 1 : 0;

    /* Sensor validity */
    pkt->internal_sht_valid = status->env.internal_valid ? 1 : 0;
    pkt->external_sht_valid = status->env.external_valid ? 1 : 0;

    /* Communication state */
    pkt->wifi_state = status->wifi_state;
    pkt->sle_state = status->sle_state;
    pkt->remote_light_state = status->remote_light_state;
    pkt->last_cmd_seq = status->last_cmd_seq;
    pkt->remote_last_ack_seq = status->remote_last_ack_seq;

    /* Fault flags */
    pkt->fault_flags = status->fault_flags;

    /* Calculate CRC16 over all preceding bytes */
    uint32_t crc_len = sizeof(main_status_packet_t) - sizeof(uint16_t);
    pkt->crc16 = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, crc_len);
}

void sle_packet_build_alert(main_status_packet_t *pkt, uint32_t fault_flags)
{
    if (pkt == NULL) return;
    memset(pkt, 0, sizeof(*pkt));

    /* Header */
    pkt->magic = SLE_PKT_MAGIC;
    pkt->version = SLE_PKT_VERSION;
    pkt->packet_type = SLE_PACKET_TYPE_ALERT;
    pkt->length = sizeof(main_status_packet_t) -
                  sizeof(pkt->magic) - sizeof(pkt->version) -
                  sizeof(pkt->packet_type) - sizeof(pkt->length);

    pkt->fault_flags = fault_flags;

    /* Fill sensor data if available */
    const system_status_t *status = sensor_manager_get_status();
    if (status != NULL) {
        pkt->seq = 0;
        pkt->uptime_ms = status->uptime_ms;

        pkt->internal_temp_c_x100 = (int16_t)(status->env.internal_temp_c * 100.0f);
        pkt->internal_rh_x100 = (uint16_t)(status->env.internal_rh * 100.0f);
        pkt->external_temp_c_x100 = (int16_t)(status->env.external_temp_c * 100.0f);
        pkt->external_rh_x100 = (uint16_t)(status->env.external_rh * 100.0f);
        pkt->dc_mv = (uint16_t)(status->power.dc_bus_v * 1000.0f);
        pkt->dc_ma = (int16_t)(status->power.dc_current_a * 1000.0f);
        pkt->ups_mv = (uint16_t)(status->power.ups_bus_v * 1000.0f);
        pkt->ups_ma = (int16_t)(status->power.ups_current_a * 1000.0f);
        pkt->sys3v3_mv = (uint16_t)(status->power.sys3v3_v * 1000.0f);
        pkt->sys3v3_ma = (int16_t)(status->power.sys3v3_current_a * 1000.0f);
        pkt->acc_x_mg = status->imu.acc_x_mg;
        pkt->acc_y_mg = status->imu.acc_y_mg;
        pkt->acc_z_mg = status->imu.acc_z_mg;
        pkt->imu_valid = status->imu.valid ? 1 : 0;
        pkt->internal_sht_valid = status->env.internal_valid ? 1 : 0;
        pkt->external_sht_valid = status->env.external_valid ? 1 : 0;
        pkt->remote_light_state = status->remote_light_state;
        pkt->last_cmd_seq = status->last_cmd_seq;
        pkt->remote_last_ack_seq = status->remote_last_ack_seq;
    }

    /* Calculate CRC16 */
    uint32_t crc_len = sizeof(main_status_packet_t) - sizeof(uint16_t);
    pkt->crc16 = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, crc_len);
}

void sle_packet_build_remote_light_cmd(remote_light_cmd_packet_t *pkt,
                                       uint32_t cmd_seq,
                                       uint16_t target_node_id,
                                       uint8_t mode,
                                       uint16_t freq_hz,
                                       uint16_t on_time_ms,
                                       uint32_t duration_ms,
                                       uint16_t start_delay_ms,
                                       uint16_t repeat_count,
                                       uint8_t duty_percent)
{
    if (pkt == NULL) return;
    memset(pkt, 0, sizeof(*pkt));

    /* Header */
    pkt->magic = SLE_PKT_MAGIC;
    pkt->version = SLE_PKT_VERSION;
    pkt->packet_type = SLE_PACKET_TYPE_REMOTE_CMD;
    pkt->length = sizeof(remote_light_cmd_packet_t) -
                  sizeof(pkt->magic) - sizeof(pkt->version) -
                  sizeof(pkt->packet_type) - sizeof(pkt->length);

    /* Command data */
    pkt->cmd_seq = cmd_seq;
    pkt->target_node_id = target_node_id;
    pkt->mode = mode;
    pkt->freq_hz = freq_hz;
    pkt->on_time_ms = on_time_ms;
    pkt->duration_ms = duration_ms;
    pkt->start_delay_ms = start_delay_ms;
    pkt->repeat_count = repeat_count;
    pkt->duty_percent = duty_percent;
    pkt->reserved = 0;

    /* Calculate CRC16 over all preceding bytes */
    uint32_t crc_len = sizeof(remote_light_cmd_packet_t) - sizeof(uint16_t);
    pkt->crc16 = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, crc_len);
}

/* ============================================================================
 * LED Sequence Command Packet Builder
 * ============================================================================ */

void sle_packet_build_led_sequence_cmd(led_sequence_cmd_packet_t *pkt,
                                       uint32_t cmd_seq,
                                       uint32_t task_hash,
                                       uint16_t target_node_id,
                                       uint8_t cmd,
                                       uint32_t period_ms,
                                       uint16_t on_time_ms,
                                       uint32_t duration_ms,
                                       uint16_t start_delay_ms,
                                       uint8_t extraction_mode)
{
    if (pkt == NULL) return;
    memset(pkt, 0, sizeof(*pkt));

    /* Header */
    pkt->magic = SLE_PKT_MAGIC;
    pkt->version = SLE_PKT_VERSION;
    pkt->packet_type = SLE_PACKET_TYPE_LED_SEQ_CMD;
    pkt->length = sizeof(led_sequence_cmd_packet_t) -
                  sizeof(pkt->magic) - sizeof(pkt->version) -
                  sizeof(pkt->packet_type) - sizeof(pkt->length);

    /* Command data */
    pkt->cmd_seq = cmd_seq;
    pkt->task_hash = task_hash;
    pkt->target_node_id = target_node_id;
    pkt->cmd = cmd;
    pkt->period_ms = period_ms;
    pkt->on_time_ms = on_time_ms;
    pkt->duration_ms = duration_ms;
    pkt->start_delay_ms = start_delay_ms;
    pkt->extraction_mode = extraction_mode;
    memset(pkt->reserved, 0, sizeof(pkt->reserved));

    /* Calculate CRC16 over all preceding bytes */
    uint32_t crc_len = sizeof(led_sequence_cmd_packet_t) - sizeof(uint16_t);
    pkt->crc16 = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, crc_len);
}

/* ============================================================================
 * Packet Validation Helpers
 * ============================================================================ */

bool sle_packet_validate_led_sequence_cmd(const led_sequence_cmd_packet_t *pkt)
{
    if (pkt == NULL) return false;

    if (pkt->magic != SLE_PKT_MAGIC) return false;
    if (pkt->version != SLE_PKT_VERSION) return false;
    if (pkt->packet_type != SLE_PACKET_TYPE_LED_SEQ_CMD) return false;

    uint32_t crc_len = sizeof(led_sequence_cmd_packet_t) - sizeof(uint16_t);
    uint16_t calc_crc = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, crc_len);
    return (calc_crc == pkt->crc16);
}

bool sle_packet_validate_remote_status(const remote_node_status_packet_t *pkt)
{
    if (pkt == NULL) return false;

    if (pkt->magic != SLE_PKT_MAGIC) return false;
    if (pkt->version != SLE_PKT_VERSION) return false;
    if (pkt->packet_type != SLE_PACKET_TYPE_REMOTE_STATUS) return false;

    uint32_t crc_len = sizeof(remote_node_status_packet_t) - sizeof(uint16_t);
    uint16_t calc_crc = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, crc_len);
    return (calc_crc == pkt->crc16);
}

bool sle_packet_validate_remote_ack(const remote_light_ack_packet_t *pkt)
{
    if (pkt == NULL) return false;

    if (pkt->magic != SLE_PKT_MAGIC) return false;
    if (pkt->version != SLE_PKT_VERSION) return false;
    if (pkt->packet_type != SLE_PACKET_TYPE_REMOTE_ACK) return false;

    uint32_t crc_len = sizeof(remote_light_ack_packet_t) - sizeof(uint16_t);
    uint16_t calc_crc = sle_calc_crc16(0xFFFF, (const uint8_t *)pkt, crc_len);
    return (calc_crc == pkt->crc16);
}
