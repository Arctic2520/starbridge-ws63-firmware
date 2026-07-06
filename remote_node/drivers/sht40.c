/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SHT40 temperature/humidity sensor driver.
 *              Internal (HW I2C1) only — no external sensor on peripheral_LED.
 */

#include "i2c.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include <string.h>
#include <stdio.h>
#include "../board_bmh63_pins.h"
#include "sht40.h"
#include "sensor_manager.h"

/* ============================================================================
 * Static State
 * ============================================================================ */
static env_status_t g_env_status = { 0 };
static bool g_internal_initialized = false;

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

static bool sht40_parse_6bytes(const uint8_t rx_buf[6],
                               float *temperature_c,
                               float *humidity_rh)
{
    if (sht40_crc8(&rx_buf[0], 2) != rx_buf[2]) {
        return false;
    }
    if (sht40_crc8(&rx_buf[3], 2) != rx_buf[5]) {
        return false;
    }

    uint16_t raw_t = ((uint16_t)rx_buf[0] << 8) | rx_buf[1];
    uint16_t raw_rh = ((uint16_t)rx_buf[3] << 8) | rx_buf[4];

    *temperature_c = -45.0f + 175.0f * (float)raw_t / 65535.0f;
    *humidity_rh = -6.0f + 125.0f * (float)raw_rh / 65535.0f;

    if (*humidity_rh < 0.0f) *humidity_rh = 0.0f;
    if (*humidity_rh > 100.0f) *humidity_rh = 100.0f;

    return true;
}

static bool sht40_read_hw_i2c(uint8_t cmd, float *temperature_c, float *humidity_rh)
{
    uint8_t rx_buf[6] = {0};
    errcode_t ret;

    i2c_data_t wr = {0};
    wr.send_buf = &cmd;
    wr.send_len = 1;
    wr.receive_buf = NULL;
    wr.receive_len = 0;

    ret = uapi_i2c_master_write(I2C_BUS_INNER, SHT40_ADDR, &wr);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40] write cmd 0x%02X failed ret=%d\r\n", cmd, (int)ret);
        return false;
    }

    osal_msleep(SHT40_MEASURE_DURATION_MS_HIGH);

    i2c_data_t rd = {0};
    rd.send_buf = NULL;
    rd.send_len = 0;
    rd.receive_buf = rx_buf;
    rd.receive_len = 6;

    ret = uapi_i2c_master_read(I2C_BUS_INNER, SHT40_ADDR, &rd);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40] read 6 bytes failed ret=%d\r\n", (int)ret);
        return false;
    }

    return sht40_parse_6bytes(rx_buf, temperature_c, humidity_rh);
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void sht40_init_internal(void)
{
    uint8_t cmd = SHT40_CMD_SOFT_RESET;
    i2c_data_t data = { 0 };
    data.send_buf = &cmd;
    data.send_len = 1;
    data.receive_buf = NULL;
    data.receive_len = 0;

    errcode_t ret = uapi_i2c_master_write(I2C_BUS_INNER, SHT40_ADDR, &data);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SHT40] reset write failed ret=%d\r\n", (int)ret);
    }
    osal_msleep(SHT40_RESET_DURATION_MS);

    g_internal_initialized = true;
    osal_printk("[SHT40] Initialized (HW I2C1, addr 0x44).\r\n");
}

/* Stub: peripheral_LED has no external SHT40 */
void sht40_init_external(void)
{
    osal_printk("[SHT40] No external SHT40 on this board.\r\n");
}

bool sht40_read(sht40_bus_t bus, float *temperature_c, float *humidity_rh)
{
    if (temperature_c == NULL || humidity_rh == NULL) {
        return false;
    }

    if (bus == SHT40_BUS_INTERNAL) {
        if (!g_internal_initialized) return false;
        return sht40_read_hw_i2c(SHT40_CMD_MEASURE_HIGH_PRECISION,
                                 temperature_c, humidity_rh);
    }
    /* External bus not supported on this board */
    return false;
}

const env_status_t *sht40_get_env_status(void)
{
    return &g_env_status;
}

bool sht40_check_condensation_risk(float internal_temp_c, float internal_rh,
                                    float external_temp_c, float external_rh)
{
    float dew_point_i = internal_temp_c - ((100.0f - internal_rh) / 5.0f);

    if ((internal_temp_c - dew_point_i) < 3.0f) return true;
    if (internal_rh > 85.0f) return true;

    unused(external_temp_c);
    unused(external_rh);
    return false;
}

void sht40_update_env_status(void)
{
    float temp, rh;

    /* Read internal only */
    if (sht40_read(SHT40_BUS_INTERNAL, &temp, &rh)) {
        g_env_status.internal_temp_c = temp;
        g_env_status.internal_rh = rh;
        g_env_status.internal_valid = true;
        sensor_manager_clear_fault(FAULT_SHT40_INTERNAL);
    } else {
        g_env_status.internal_valid = false;
        sensor_manager_set_fault(FAULT_SHT40_INTERNAL);
    }

    /* No external SHT40 on this board */
    g_env_status.external_valid = false;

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
    if (debug == NULL) return false;
    memset(debug, 0, sizeof(*debug));

    debug->internal_i2c_ok = g_internal_initialized;
    debug->internal_valid = g_env_status.internal_valid;
    debug->internal_temp_x100 = (int32_t)(g_env_status.internal_temp_c * 100.0f);
    debug->internal_rh_x100 = (int32_t)(g_env_status.internal_rh * 100.0f);
    snprintf(debug->internal_last_error, sizeof(debug->internal_last_error),
             g_env_status.internal_valid ? "OK" : "read/crc failed");

    return true;
}
