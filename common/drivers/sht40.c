/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Unified SHT40 temperature/humidity sensor driver.
 *              Supports internal HW I2C1 on all boards, and external SW I2C
 *              when BOARD_HAS_EXTERNAL_SHT40 is enabled.
 */

#include <string.h>
#include <stdio.h>
#include "sht40.h"

/* ============================================================================
 * Pure CRC8, Frame Conversion & Condensation Helpers (host-testable)
 * ============================================================================ */

uint8_t sht40_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0xFFU;
    for (uint8_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++) {
            if (crc & 0x80U) {
                crc = (uint8_t)((crc << 1) ^ 0x31U);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

bool sht40_parse_raw_frame(const uint8_t rx_buf[6], float *temperature_c, float *humidity_rh)
{
    if (rx_buf == NULL || temperature_c == NULL || humidity_rh == NULL) {
        return false;
    }
    if (sht40_crc8(&rx_buf[0], 2) != rx_buf[2] ||
        sht40_crc8(&rx_buf[3], 2) != rx_buf[5]) {
        return false;
    }

    uint16_t raw_t = (uint16_t)(((uint16_t)rx_buf[0] << 8) | rx_buf[1]);
    uint16_t raw_rh = (uint16_t)(((uint16_t)rx_buf[3] << 8) | rx_buf[4]);

    *temperature_c = -45.0f + 175.0f * (float)raw_t / 65535.0f;
    *humidity_rh = -6.0f + 125.0f * (float)raw_rh / 65535.0f;

    if (*humidity_rh < 0.0f) {
        *humidity_rh = 0.0f;
    } else if (*humidity_rh > 100.0f) {
        *humidity_rh = 100.0f;
    }
    return true;
}

bool sht40_eval_condensation_risk(float internal_temp_c, float internal_rh,
                                  bool external_valid, float external_temp_c)
{
    /* Simplified dew-point approximation: Td ≈ T - (100 - RH) / 5 */
    float dew_point_c = internal_temp_c - ((100.0f - internal_rh) / 5.0f);

    if (internal_rh >= 85.0f) {
        return true;
    }
    /* When external enclosure ambient is colder than (internal dew point + 2C margin),
     * moisture inside the enclosure can condense on the inner wall. */
    if (external_valid && (external_temp_c <= (dew_point_c + 2.0f))) {
        return true;
    }
    return false;
}

bool sht40_check_condensation_risk(float internal_temp_c, float internal_rh,
                                   float external_temp_c, float external_rh)
{
    (void)external_rh;
    return sht40_eval_condensation_risk(internal_temp_c, internal_rh, false, external_temp_c);
}

#ifndef STARBRIDGE_HOST_TEST

#include "i2c.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include "board_bmh63_pins.h"
#include "sensor_manager.h"
#if defined(BOARD_HAS_EXTERNAL_SHT40) && BOARD_HAS_EXTERNAL_SHT40
#include "soft_i2c.h"
#endif

static env_status_t g_env_status = { 0 };
static bool g_internal_initialized = false;
#if defined(BOARD_HAS_EXTERNAL_SHT40) && BOARD_HAS_EXTERNAL_SHT40
static bool g_external_initialized = false;
#endif
static sht40_debug_t g_sht40_debug = { 0 };

static bool sht40_read_hw_i2c(uint8_t cmd, float *temperature_c, float *humidity_rh)
{
    uint8_t rx_buf[6] = { 0 };
    i2c_data_t wr = { .send_buf = &cmd, .send_len = 1 };

    errcode_t ret = uapi_i2c_master_write(I2C_BUS_INNER, SHT40_ADDR, &wr);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40-IN] write cmd 0x%02X failed ret=%d\r\n", cmd, (int)ret);
        return false;
    }

    osal_msleep(SHT40_MEASURE_DURATION_MS_HIGH);

    i2c_data_t rd = { .receive_buf = rx_buf, .receive_len = 6 };
    ret = uapi_i2c_master_read(I2C_BUS_INNER, SHT40_ADDR, &rd);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40-IN] read 6 bytes failed ret=%d\r\n", (int)ret);
        return false;
    }

    return sht40_parse_raw_frame(rx_buf, temperature_c, humidity_rh);
}

#if defined(BOARD_HAS_EXTERNAL_SHT40) && BOARD_HAS_EXTERNAL_SHT40
static bool sht40_read_sw_i2c(uint8_t cmd, float *temperature_c, float *humidity_rh)
{
    uint8_t rx_buf[6] = { 0 };
    if (!soft_i2c_write(SHT40_ADDR, &cmd, 1)) {
        osal_printk("[SHT40-OUT] write cmd 0x%02X failed\r\n", cmd);
        return false;
    }
    osal_msleep(SHT40_MEASURE_DURATION_MS_HIGH);
    if (!soft_i2c_read(SHT40_ADDR, rx_buf, 6)) {
        osal_printk("[SHT40-OUT] read 6 bytes failed\r\n");
        return false;
    }
    return sht40_parse_raw_frame(rx_buf, temperature_c, humidity_rh);
}
#endif

void sht40_init_internal(void)
{
    uint8_t cmd = SHT40_CMD_SOFT_RESET;
    i2c_data_t data = { .send_buf = &cmd, .send_len = 1 };
    errcode_t ret = uapi_i2c_master_write(I2C_BUS_INNER, SHT40_ADDR, &data);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40-IN] reset write failed ret=%d\r\n", (int)ret);
    }
    osal_msleep(SHT40_RESET_DURATION_MS);

    g_internal_initialized = true;
    osal_printk("[SHT40-IN] Initialized (HW I2C1, addr 0x44).\r\n");
}

void sht40_init_external(void)
{
#if defined(BOARD_HAS_EXTERNAL_SHT40) && BOARD_HAS_EXTERNAL_SHT40
    uint8_t cmd = SHT40_CMD_SOFT_RESET;
    if (!soft_i2c_write(SHT40_ADDR, &cmd, 1)) {
        osal_printk("[SHT40-OUT] reset write failed\r\n");
    }
    osal_msleep(SHT40_RESET_DURATION_MS);

    g_external_initialized = true;
    osal_printk("[SHT40-OUT] Initialized (SW I2C, addr 0x44).\r\n");
#else
    osal_printk("[SHT40] External SHT40 not populated on this board.\r\n");
#endif
}

bool sht40_read(sht40_bus_t bus, float *temperature_c, float *humidity_rh)
{
    if (temperature_c == NULL || humidity_rh == NULL) {
        return false;
    }

    if (bus == SHT40_BUS_INTERNAL) {
        if (!g_internal_initialized) return false;
        bool ok = sht40_read_hw_i2c(SHT40_CMD_MEASURE_HIGH_PRECISION, temperature_c, humidity_rh);
        g_sht40_debug.internal_i2c_ok = ok;
        g_sht40_debug.internal_crc_ok = ok;
        g_sht40_debug.internal_valid = ok;
        if (ok) {
            g_sht40_debug.internal_temp_x100 = (int32_t)(*temperature_c * 100.0f);
            g_sht40_debug.internal_rh_x100 = (int32_t)(*humidity_rh * 100.0f);
            snprintf(g_sht40_debug.internal_last_error, sizeof(g_sht40_debug.internal_last_error), "OK");
        } else {
            snprintf(g_sht40_debug.internal_last_error, sizeof(g_sht40_debug.internal_last_error),
                     "read or crc failed");
        }
        return ok;
    }

#if defined(BOARD_HAS_EXTERNAL_SHT40) && BOARD_HAS_EXTERNAL_SHT40
    if (!g_external_initialized) return false;
    bool ok = sht40_read_sw_i2c(SHT40_CMD_MEASURE_HIGH_PRECISION, temperature_c, humidity_rh);
    g_sht40_debug.external_i2c_ok = ok;
    g_sht40_debug.external_crc_ok = ok;
    g_sht40_debug.external_valid = ok;
    if (ok) {
        g_sht40_debug.external_temp_x100 = (int32_t)(*temperature_c * 100.0f);
        g_sht40_debug.external_rh_x100 = (int32_t)(*humidity_rh * 100.0f);
        snprintf(g_sht40_debug.external_last_error, sizeof(g_sht40_debug.external_last_error), "OK");
    } else {
        snprintf(g_sht40_debug.external_last_error, sizeof(g_sht40_debug.external_last_error),
                 "read or crc failed, or probe not connected");
    }
    return ok;
#else
    return false;
#endif
}

const env_status_t *sht40_get_env_status(void)
{
    return &g_env_status;
}

void sht40_update_env_status(void)
{
    float temp = 0.0f;
    float rh = 0.0f;

    if (sht40_read(SHT40_BUS_INTERNAL, &temp, &rh)) {
        g_env_status.internal_temp_c = temp;
        g_env_status.internal_rh = rh;
        g_env_status.internal_valid = true;
        sensor_manager_clear_fault(FAULT_SHT40_INTERNAL);
    } else {
        g_env_status.internal_valid = false;
        sensor_manager_set_fault(FAULT_SHT40_INTERNAL);
    }

#if defined(BOARD_HAS_EXTERNAL_SHT40) && BOARD_HAS_EXTERNAL_SHT40
    if (sht40_read(SHT40_BUS_EXTERNAL, &temp, &rh)) {
        g_env_status.external_temp_c = temp;
        g_env_status.external_rh = rh;
        g_env_status.external_valid = true;
        sensor_manager_clear_fault(FAULT_SHT40_EXTERNAL);
    } else {
        g_env_status.external_valid = false;
        sensor_manager_set_fault(FAULT_SHT40_EXTERNAL);
    }
#else
    g_env_status.external_valid = false;
#endif

    /* Only evaluate condensation risk when internal reading is valid */
    if (g_env_status.internal_valid) {
        g_env_status.condensation_risk = sht40_eval_condensation_risk(
            g_env_status.internal_temp_c,
            g_env_status.internal_rh,
            g_env_status.external_valid,
            g_env_status.external_temp_c);
        if (g_env_status.condensation_risk) {
            sensor_manager_set_fault(FAULT_CONDENSATION_RISK);
        } else {
            sensor_manager_clear_fault(FAULT_CONDENSATION_RISK);
        }
    } else {
        g_env_status.condensation_risk = false;
        sensor_manager_clear_fault(FAULT_CONDENSATION_RISK);
    }
}

bool sht40_get_debug_info(sht40_debug_t *debug)
{
    if (debug == NULL) return false;
    *debug = g_sht40_debug;
    return true;
}

#endif /* STARBRIDGE_HOST_TEST */
