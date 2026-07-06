/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SHT40 temperature/humidity sensor driver.
 *              Supports internal SHT40 (HW I2C) and external SHT40 (SW I2C).
 *              Corrected flow: write command → delay 10ms → read 6 bytes.
 */

#include "i2c.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include <string.h>
#include <stdio.h>
#include "../board_bmh63_pins.h"
#include "sht40.h"
#include "soft_i2c.h"
#include "sensor_manager.h"

/* ============================================================================
 * Static State
 * ============================================================================ */
static env_status_t g_env_status = { 0 };
static bool g_internal_initialized = false;
static bool g_external_initialized = false;
static sht40_debug_t g_sht40_debug = { 0 };

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

/* CRC-8 for SHT4x (polynomial 0x31, initial 0xFF) */
static uint8_t sht40_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0xFF;
    for (uint8_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++) {
            if (crc & 0x80) {
                crc = (uint8_t)((crc << 1) ^ 0x31);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

/* Unified parse of 6-byte SHT4x response:
 *   rx_buf[0:1] = temperature raw (MSB first)
 *   rx_buf[2]   = temperature CRC
 *   rx_buf[3:4] = humidity raw (MSB first)
 *   rx_buf[5]   = humidity CRC
 *
 * Returns true if both CRCs pass and conversion succeeds.
 */
static bool sht40_parse_6bytes(const uint8_t rx_buf[6],
                               float *temperature_c,
                               float *humidity_rh)
{
    /* Verify temperature CRC */
    if (sht40_crc8(&rx_buf[0], 2) != rx_buf[2]) {
        return false;
    }
    /* Verify humidity CRC */
    if (sht40_crc8(&rx_buf[3], 2) != rx_buf[5]) {
        return false;
    }

    uint16_t raw_t = ((uint16_t)rx_buf[0] << 8) | rx_buf[1];
    uint16_t raw_rh = ((uint16_t)rx_buf[3] << 8) | rx_buf[4];

    /* Formula from datasheet: T[C] = -45 + 175 * (St / (2^16 - 1)) */
    *temperature_c = -45.0f + 175.0f * (float)raw_t / 65535.0f;

    /* Formula from datasheet: RH[%] = -6 + 125 * (Srh / (2^16 - 1)) */
    *humidity_rh = -6.0f + 125.0f * (float)raw_rh / 65535.0f;

    /* Clamp humidity to 0-100% */
    if (*humidity_rh < 0.0f) {
        *humidity_rh = 0.0f;
    }
    if (*humidity_rh > 100.0f) {
        *humidity_rh = 100.0f;
    }

    return true;
}

/* Read SHT4x via hardware I2C bus.
 * Correct flow: write command → delay → read 6 bytes (two separate I2C transactions). */
static bool sht40_read_hw_i2c(uint8_t cmd, float *temperature_c, float *humidity_rh)
{
    uint8_t rx_buf[6] = {0};
    errcode_t ret;

    /* Step 1: Write measurement command */
    i2c_data_t wr = {0};
    wr.send_buf = &cmd;
    wr.send_len = 1;
    wr.receive_buf = NULL;
    wr.receive_len = 0;

    ret = uapi_i2c_master_write(I2C_BUS_INNER, SHT40_ADDR, &wr);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40-IN] write cmd 0x%02X failed ret=%d\r\n", cmd, (int)ret);
        return false;
    }

    /* Step 2: Wait for measurement to complete (~10ms for high precision) */
    osal_msleep(SHT40_MEASURE_DURATION_MS_HIGH);

    /* Step 3: Read 6 bytes (temperature + CRC + humidity + CRC) */
    i2c_data_t rd = {0};
    rd.send_buf = NULL;
    rd.send_len = 0;
    rd.receive_buf = rx_buf;
    rd.receive_len = 6;

    ret = uapi_i2c_master_read(I2C_BUS_INNER, SHT40_ADDR, &rd);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40-IN] read 6 bytes failed ret=%d\r\n", (int)ret);
        return false;
    }

    /* Step 4: CRC check and convert */
    return sht40_parse_6bytes(rx_buf, temperature_c, humidity_rh);
}

/* Read SHT4x via software I2C bus.
 * Correct flow: write command → delay → read 6 bytes (two separate transactions). */
static bool sht40_read_sw_i2c(uint8_t cmd, float *temperature_c, float *humidity_rh)
{
    uint8_t rx_buf[6] = {0};

    /* Step 1: Write measurement command */
    if (!soft_i2c_write(SHT40_ADDR, &cmd, 1)) {
        osal_printk("[SHT40-OUT] write cmd 0x%02X failed\r\n", cmd);
        return false;
    }

    /* Step 2: Wait for measurement to complete */
    osal_msleep(SHT40_MEASURE_DURATION_MS_HIGH);

    /* Step 3: Read 6 bytes */
    if (!soft_i2c_read(SHT40_ADDR, rx_buf, 6)) {
        osal_printk("[SHT40-OUT] read 6 bytes failed\r\n");
        return false;
    }

    /* Step 4: CRC check and convert */
    return sht40_parse_6bytes(rx_buf, temperature_c, humidity_rh);
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void sht40_init_internal(void)
{
    /* Internal SHT40 is on the HW I2C1 bus, already initialized by board init.
     * Do a soft reset to ensure proper state. */
    uint8_t cmd = SHT40_CMD_SOFT_RESET;
    i2c_data_t data = { 0 };
    data.send_buf = &cmd;
    data.send_len = 1;
    data.receive_buf = NULL;
    data.receive_len = 0;

    errcode_t ret = uapi_i2c_master_write(I2C_BUS_INNER, SHT40_ADDR, &data);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40-IN] reset write failed ret=%d\r\n", (int)ret);
        /* Continue anyway - may not be fatal */
    }
    osal_msleep(SHT40_RESET_DURATION_MS);

    g_internal_initialized = true;
    osal_printk("[SHT40-IN] Initialized (HW I2C, addr 0x44).\r\n");
}

void sht40_init_external(void)
{
    /* External SHT40 is on the software I2C bus.
     * Soft reset via SW I2C. */
    uint8_t cmd = SHT40_CMD_SOFT_RESET;
    if (!soft_i2c_write(SHT40_ADDR, &cmd, 1)) {
        osal_printk("[SHT40-OUT] reset write failed\r\n");
    }
    osal_msleep(SHT40_RESET_DURATION_MS);

    g_external_initialized = true;
    osal_printk("[SHT40-OUT] Initialized (SW I2C, addr 0x44).\r\n");
}

bool sht40_read(sht40_bus_t bus, float *temperature_c, float *humidity_rh)
{
    if (temperature_c == NULL || humidity_rh == NULL) {
        return false;
    }

    bool success;
    if (bus == SHT40_BUS_INTERNAL) {
        if (!g_internal_initialized) {
            return false;
        }
        success = sht40_read_hw_i2c(SHT40_CMD_MEASURE_HIGH_PRECISION, temperature_c, humidity_rh);
        g_sht40_debug.internal_i2c_ok = success;
        g_sht40_debug.internal_crc_ok = success;
        g_sht40_debug.internal_valid = (success);
        if (success) {
            g_sht40_debug.internal_temp_x100 = (int32_t)(*temperature_c * 100.0f);
            g_sht40_debug.internal_rh_x100 = (int32_t)(*humidity_rh * 100.0f);
        } else {
            snprintf(g_sht40_debug.internal_last_error, sizeof(g_sht40_debug.internal_last_error),
                     "read or crc failed");
        }
    } else {
        if (!g_external_initialized) {
            return false;
        }
        success = sht40_read_sw_i2c(SHT40_CMD_MEASURE_HIGH_PRECISION, temperature_c, humidity_rh);
        g_sht40_debug.external_i2c_ok = success;
        g_sht40_debug.external_crc_ok = success;
        g_sht40_debug.external_valid = (success);
        if (success) {
            g_sht40_debug.external_temp_x100 = (int32_t)(*temperature_c * 100.0f);
            g_sht40_debug.external_rh_x100 = (int32_t)(*humidity_rh * 100.0f);
        } else {
            snprintf(g_sht40_debug.external_last_error, sizeof(g_sht40_debug.external_last_error),
                     "read or crc failed, or probe not connected");
        }
    }

    return success;
}

const env_status_t *sht40_get_env_status(void)
{
    return &g_env_status;
}

bool sht40_check_condensation_risk(float internal_temp_c, float internal_rh,
                                    float external_temp_c, float external_rh)
{
    /* Simple dew point approximation (Magnus formula simplified):
     * Td ≈ T - ((100 - RH) / 5) */

    float dew_point_i = internal_temp_c - ((100.0f - internal_rh) / 5.0f);

    /* Condensation risk if:
     * 1. Internal temperature is within 3°C of internal dew point
     * 2. Internal RH > 85% */
    if ((internal_temp_c - dew_point_i) < 3.0f) {
        return true;
    }
    if (internal_rh > 85.0f) {
        return true;
    }
    /* Temperature differential risk */
    unused(external_temp_c);
    unused(external_rh);

    return false;
}

/* ============================================================================
 * Update environment status (called by sensor manager)
 * ============================================================================ */

void sht40_update_env_status(void)
{
    float temp, rh;

    /* Read internal */
    if (sht40_read(SHT40_BUS_INTERNAL, &temp, &rh)) {
        g_env_status.internal_temp_c = temp;
        g_env_status.internal_rh = rh;
        g_env_status.internal_valid = true;
        sensor_manager_clear_fault(FAULT_SHT40_INTERNAL);
    } else {
        g_env_status.internal_valid = false;
        sensor_manager_set_fault(FAULT_SHT40_INTERNAL);
    }

    /* Read external */
    if (sht40_read(SHT40_BUS_EXTERNAL, &temp, &rh)) {
        g_env_status.external_temp_c = temp;
        g_env_status.external_rh = rh;
        g_env_status.external_valid = true;
        sensor_manager_clear_fault(FAULT_SHT40_EXTERNAL);
    } else {
        g_env_status.external_valid = false;
        sensor_manager_set_fault(FAULT_SHT40_EXTERNAL);
    }

    /* Check condensation risk */
    g_env_status.condensation_risk = sht40_check_condensation_risk(
        g_env_status.internal_temp_c, g_env_status.internal_rh,
        g_env_status.external_temp_c, g_env_status.external_rh);

    if (g_env_status.condensation_risk) {
        sensor_manager_set_fault(FAULT_CONDENSATION_RISK);
    } else {
        sensor_manager_clear_fault(FAULT_CONDENSATION_RISK);
    }
}

bool sht40_get_debug_info(sht40_debug_t *debug)
{
    if (debug == NULL) {
        return false;
    }

    *debug = g_sht40_debug;
    return true;
}
