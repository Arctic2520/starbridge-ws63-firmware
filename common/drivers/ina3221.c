/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: INA3221 three-channel power monitor driver (shared by master & remote).
 *              Communicates via internal I2C bus at address 0x40.
 *              Fixes bits [15:3] signed shunt-voltage scaling (/ 8, LSB = 40 uV)
 *              and supports board-specific CH1 shunt resistor defaults (20 mOhm on
 *              master DC input, 100 mOhm on remote solar input).
 */

#include <string.h>
#include <stdio.h>
#include "ina3221.h"

/* ============================================================================
 * Pure Register Conversion Helpers (always compiled, including host unit tests)
 * ============================================================================ */
#define INA3221_SHUNT_LSB_UV        40

int32_t ina3221_calc_bus_mv(uint16_t bus_raw)
{
    /* Bus voltage is stored in bits [15:3], LSB = 8 mV */
    uint16_t counts = (uint16_t)(bus_raw >> 3);
    return (int32_t)counts * 8;
}

float ina3221_calc_bus_v(uint16_t bus_raw)
{
    return (float)ina3221_calc_bus_mv(bus_raw) * 0.001f;
}

int32_t ina3221_calc_shunt_ma(int16_t shunt_raw, uint32_t shunt_mohm)
{
    if (shunt_mohm == 0) {
        return 0;
    }
    /* Signed 13-bit sample occupies bits [15:3]; divide by 8 to preserve sign portably.
     * uV / mOhm = mA. */
    int32_t shunt_counts = (int32_t)shunt_raw / 8;
    int32_t shunt_uv = shunt_counts * INA3221_SHUNT_LSB_UV;
    return shunt_uv / (int32_t)shunt_mohm;
}

float ina3221_calc_current_a(int16_t shunt_raw, uint32_t shunt_mohm)
{
    if (shunt_mohm == 0) {
        return 0.0f;
    }
    int32_t shunt_counts = (int32_t)shunt_raw / 8;
    int32_t shunt_uv = shunt_counts * INA3221_SHUNT_LSB_UV;
    return (float)shunt_uv / (float)(shunt_mohm * 1000UL);
}

#ifndef STARBRIDGE_HOST_TEST

#include "pinctrl.h"
#include "gpio.h"
#include "i2c.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include "board_bmh63_pins.h"
#include "sensor_manager.h"

/* ============================================================================
 * INA3221 Register Map
 * ============================================================================ */
#define INA3221_REG_CONFIG          0x00
#define INA3221_REG_CH1_SHUNT_V     0x01
#define INA3221_REG_CH1_BUS_V       0x02
#define INA3221_REG_CH2_SHUNT_V     0x03
#define INA3221_REG_CH2_BUS_V       0x04
#define INA3221_REG_CH3_SHUNT_V     0x05
#define INA3221_REG_CH3_BUS_V       0x06
#define INA3221_REG_CH1_CRIT_LIMIT  0x07
#define INA3221_REG_CH1_WARN_LIMIT  0x08
#define INA3221_REG_CH2_CRIT_LIMIT  0x09
#define INA3221_REG_CH2_WARN_LIMIT  0x0A
#define INA3221_REG_CH3_CRIT_LIMIT  0x0B
#define INA3221_REG_CH3_WARN_LIMIT  0x0C
#define INA3221_REG_MFG_ID          0xFE
#define INA3221_REG_DIE_ID          0xFF

#define INA3221_CONFIG_RST             0x8000U
#define INA3221_CONFIG_CH1_EN          (1U << 14)
#define INA3221_CONFIG_CH2_EN          (1U << 13)
#define INA3221_CONFIG_CH3_EN          (1U << 12)
#define INA3221_CONFIG_AVG_128         (0x04U << 9)
#define INA3221_CONFIG_VBUS_CT_1100US  (0x04U << 6)
#define INA3221_CONFIG_VSH_CT_1100US   (0x04U << 3)
#define INA3221_CONFIG_MODE_POWERDOWN  0x00U
#define INA3221_CONFIG_MODE_SHUNT_BUS_CONT 0x07U

/* Board-specific CH1 shunt fallback (20 mOhm on master, 100 mOhm on remote solar) */
#ifndef BOARD_DEFAULT_INA3221_CH1_SHUNT_MOHM
#define BOARD_DEFAULT_INA3221_CH1_SHUNT_MOHM 20
#endif

#ifndef CONFIG_INA3221_CH1_SHUNT_MOHM
#define CONFIG_INA3221_CH1_SHUNT_MOHM BOARD_DEFAULT_INA3221_CH1_SHUNT_MOHM
#endif
#ifndef CONFIG_INA3221_CH2_SHUNT_MOHM
#define CONFIG_INA3221_CH2_SHUNT_MOHM 20
#endif
#ifndef CONFIG_INA3221_CH3_SHUNT_MOHM
#define CONFIG_INA3221_CH3_SHUNT_MOHM 50
#endif
#ifndef CONFIG_INA3221_DEFAULT_MODE
#define CONFIG_INA3221_DEFAULT_MODE   0
#endif
#ifndef GPIO_TRIG_FALLING
#define GPIO_TRIG_FALLING             2
#endif

/* ============================================================================
 * Static State
 * ============================================================================ */
static power_status_t g_power_status = { 0 };
static ina_work_mode_t g_work_mode = INA_MODE_REALTIME_ALERT;
static bool g_initialized = false;
static ina3221_debug_t g_ina_debug = { 0 };

static volatile bool g_ina_warn_event = false;
static volatile bool g_ina_crit_event = false;

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

static errcode_t ina3221_write_reg(uint8_t reg, uint16_t value)
{
    i2c_data_t data = { 0 };
    uint8_t tx_buf[3] = {
        reg,
        (uint8_t)((value >> 8) & 0xFFU),
        (uint8_t)(value & 0xFFU),
    };

    data.send_buf = tx_buf;
    data.send_len = 3;
    return uapi_i2c_master_write(I2C_BUS_INNER, INA3221_ADDR, &data);
}

static errcode_t ina3221_read_reg(uint8_t reg, uint16_t *value)
{
    if (value == NULL) return ERRCODE_FAIL;

    uint8_t rx_buf[2] = { 0 };
    *value = 0;

    i2c_data_t data = {
        .send_buf = &reg,
        .send_len = 1,
        .receive_buf = rx_buf,
        .receive_len = 2,
    };

    errcode_t ret = uapi_i2c_master_writeread(I2C_BUS_INNER, INA3221_ADDR, &data);
    g_ina_debug.last_i2c_ret = (int)ret;
    if (ret == ERRCODE_SUCC) {
        *value = (uint16_t)(((uint16_t)rx_buf[0] << 8) | (uint16_t)rx_buf[1]);
    }
    return ret;
}

static bool ina3221_read_channel(uint8_t shunt_reg, uint8_t bus_reg,
                                 float *current_a, float *bus_v,
                                 uint32_t shunt_mohm)
{
    uint16_t raw = 0;
    if (ina3221_read_reg(shunt_reg, &raw) != ERRCODE_SUCC) {
        return false;
    }
    *current_a = ina3221_calc_current_a((int16_t)raw, shunt_mohm);

    if (ina3221_read_reg(bus_reg, &raw) != ERRCODE_SUCC) {
        return false;
    }
    *bus_v = ina3221_calc_bus_v(raw);
    return true;
}

static void ina_warn_callback(pin_t pin, uintptr_t param)
{
    unused(param);
    if (pin == PIN_INA_WARN) {
        g_ina_warn_event = true;
    }
}

static void ina_crit_callback(pin_t pin, uintptr_t param)
{
    unused(param);
    if (pin == PIN_INA_CRIT) {
        g_ina_crit_event = true;
    }
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void ina3221_init(void)
{
    errcode_t ret;
    uint16_t reg_val = 0;

    ret = ina3221_write_reg(INA3221_REG_CONFIG, INA3221_CONFIG_RST);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[INA3221] Reset failed ret=%d\r\n", (int)ret);
        g_ina_debug.i2c_ok = false;
        g_ina_debug.id_ok = false;
        g_ina_debug.last_i2c_ret = (int)ret;
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error), "reset failed");
        sensor_manager_set_fault(FAULT_INA3221);
        return;
    }
    osal_msleep(1);

    uint16_t config = INA3221_CONFIG_CH1_EN |
                      INA3221_CONFIG_CH2_EN |
                      INA3221_CONFIG_CH3_EN |
                      INA3221_CONFIG_AVG_128 |
                      INA3221_CONFIG_VBUS_CT_1100US |
                      INA3221_CONFIG_VSH_CT_1100US |
                      INA3221_CONFIG_MODE_SHUNT_BUS_CONT;

    ret = ina3221_write_reg(INA3221_REG_CONFIG, config);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[INA3221] Config write failed ret=%d\r\n", (int)ret);
        g_ina_debug.i2c_ok = false;
        g_ina_debug.id_ok = false;
        g_ina_debug.last_i2c_ret = (int)ret;
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error), "config write failed");
        sensor_manager_set_fault(FAULT_INA3221);
        return;
    }

    (void)ina3221_write_reg(INA3221_REG_CH1_WARN_LIMIT, 0x7FFF);
    (void)ina3221_write_reg(INA3221_REG_CH2_WARN_LIMIT, 0x7FFF);
    (void)ina3221_write_reg(INA3221_REG_CH3_WARN_LIMIT, 0x7FFF);

    memset(&g_ina_debug, 0, sizeof(g_ina_debug));
    ret = ina3221_read_reg(INA3221_REG_MFG_ID, &reg_val);
    if (ret == ERRCODE_SUCC) {
        g_ina_debug.mfg_id = reg_val;
        g_ina_debug.i2c_ok = true;
        osal_printk("[INA3221] Initialized, MFG ID: 0x%04X (shunt=%d/%d/%d mOhm)\r\n",
                    reg_val,
                    (int)CONFIG_INA3221_CH1_SHUNT_MOHM,
                    (int)CONFIG_INA3221_CH2_SHUNT_MOHM,
                    (int)CONFIG_INA3221_CH3_SHUNT_MOHM);
    } else {
        g_ina_debug.i2c_ok = false;
        g_ina_debug.last_i2c_ret = (int)ret;
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error), "read mfg id failed");
    }

    uint16_t die_val = 0;
    if (ina3221_read_reg(INA3221_REG_DIE_ID, &die_val) == ERRCODE_SUCC) {
        g_ina_debug.die_id = die_val;
    }
    (void)ina3221_read_reg(INA3221_REG_CONFIG, &g_ina_debug.config_reg);

    g_ina_debug.id_ok = (g_ina_debug.mfg_id == 0x5449U);
    if (g_ina_debug.id_ok) {
        sensor_manager_clear_fault(FAULT_INA3221);
    } else {
        sensor_manager_set_fault(FAULT_INA3221);
    }

    ina3221_alert_interrupt_init();
    g_initialized = true;
    ina3221_set_work_mode((CONFIG_INA3221_DEFAULT_MODE == 1)
                          ? INA_MODE_PERIODIC_LOG
                          : INA_MODE_REALTIME_ALERT);
}

bool ina3221_read(power_status_t *status)
{
    if (!g_initialized || status == NULL) {
        if (status != NULL) {
            memset(status, 0, sizeof(*status));
        }
        sensor_manager_set_fault(FAULT_INA3221);
        return false;
    }
    memset(status, 0, sizeof(*status));

    if (!g_ina_debug.id_ok) {
        sensor_manager_set_fault(FAULT_INA3221);
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error),
                 "mfg id invalid 0x%04X", g_ina_debug.mfg_id);
        return false;
    }

    bool ch1_ok = ina3221_read_channel(
        INA3221_REG_CH1_SHUNT_V, INA3221_REG_CH1_BUS_V,
        &status->dc_current_a, &status->dc_bus_v,
        CONFIG_INA3221_CH1_SHUNT_MOHM);

    bool ch2_ok = ina3221_read_channel(
        INA3221_REG_CH2_SHUNT_V, INA3221_REG_CH2_BUS_V,
        &status->ups_current_a, &status->ups_bus_v,
        CONFIG_INA3221_CH2_SHUNT_MOHM);

    bool ch3_ok = ina3221_read_channel(
        INA3221_REG_CH3_SHUNT_V, INA3221_REG_CH3_BUS_V,
        &status->sys3v3_current_a, &status->sys3v3_v,
        CONFIG_INA3221_CH3_SHUNT_MOHM);

    status->valid = (ch1_ok && ch2_ok && ch3_ok);
    if (status->valid) {
        sensor_manager_clear_fault(FAULT_INA3221);
        status->dc_present = (status->dc_bus_v > 10.0f);
        status->ups_present = (status->ups_bus_v > 10.0f);
        status->using_dc = status->dc_present && (status->dc_current_a > 0.02f);
        status->using_ups = status->ups_present && (status->ups_current_a > 0.02f);

        if (status->sys3v3_v < 3.1f || status->sys3v3_v > 3.6f) {
            sensor_manager_set_fault(FAULT_SYS3V3_LOW);
        } else {
            sensor_manager_clear_fault(FAULT_SYS3V3_LOW);
        }

        if (status->dc_present && status->dc_bus_v < 10.5f) {
            sensor_manager_set_fault(FAULT_DC_LOW);
        } else {
            sensor_manager_clear_fault(FAULT_DC_LOW);
        }

        if (status->ups_present && status->ups_bus_v < 10.5f) {
            sensor_manager_set_fault(FAULT_UPS_LOW);
        } else {
            sensor_manager_clear_fault(FAULT_UPS_LOW);
        }
    } else {
        sensor_manager_set_fault(FAULT_INA3221);
        sensor_manager_clear_fault(FAULT_SYS3V3_LOW);
        sensor_manager_clear_fault(FAULT_DC_LOW);
        sensor_manager_clear_fault(FAULT_UPS_LOW);
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error),
                 "channel read failed ch1=%d ch2=%d ch3=%d",
                 (int)ch1_ok, (int)ch2_ok, (int)ch3_ok);
    }

    memcpy(&g_power_status, status, sizeof(*status));
    return status->valid;
}

void ina3221_process_alert_events(void)
{
    bool warn = g_ina_warn_event;
    bool crit = g_ina_crit_event;

    if (!warn && !crit) {
        return;
    }

    g_ina_warn_event = false;
    g_ina_crit_event = false;

    osal_printk("[INA3221] Alert event: warn=%d crit=%d\r\n", (int)warn, (int)crit);

    power_status_t status;
    if (ina3221_read(&status)) {
        sensor_manager_set_fault(FAULT_POWER_OVER_CURRENT);
    }
}

void ina3221_set_work_mode(ina_work_mode_t mode)
{
    if (!g_initialized) return;

    uint16_t config = INA3221_CONFIG_CH1_EN |
                      INA3221_CONFIG_CH2_EN |
                      INA3221_CONFIG_CH3_EN |
                      INA3221_CONFIG_AVG_128 |
                      INA3221_CONFIG_VBUS_CT_1100US |
                      INA3221_CONFIG_VSH_CT_1100US |
                      ((mode == INA_MODE_REALTIME_ALERT)
                       ? INA3221_CONFIG_MODE_SHUNT_BUS_CONT
                       : INA3221_CONFIG_MODE_POWERDOWN);

    (void)ina3221_write_reg(INA3221_REG_CONFIG, config);
    g_work_mode = mode;
}

ina_work_mode_t ina3221_get_work_mode(void)
{
    return g_work_mode;
}

void ina3221_alert_interrupt_init(void)
{
    uapi_pin_set_mode(PIN_INA_WARN, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_WARN, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_WARN, PIN_PULL_TYPE_UP);
    uapi_gpio_register_isr_func(PIN_INA_WARN, GPIO_TRIG_FALLING, ina_warn_callback);

    uapi_pin_set_mode(PIN_INA_CRIT, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_CRIT, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_CRIT, PIN_PULL_TYPE_UP);
    uapi_gpio_register_isr_func(PIN_INA_CRIT, GPIO_TRIG_FALLING, ina_crit_callback);
}

const power_status_t *ina3221_get_latest_status(void)
{
    return &g_power_status;
}

bool ina3221_get_debug_info(ina3221_debug_t *debug)
{
    if (debug == NULL) return false;
    *debug = g_ina_debug;
    return true;
}

bool ina3221_read_raw_debug(ina3221_debug_t *debug)
{
    if (debug == NULL) return false;
    memset(debug, 0, sizeof(*debug));

    if (ina3221_read_reg(INA3221_REG_MFG_ID, &debug->mfg_id) != ERRCODE_SUCC) {
        debug->i2c_ok = false;
        snprintf(debug->last_error, sizeof(debug->last_error), "read mfg failed");
        debug->last_i2c_ret = -1;
        return false;
    }

    (void)ina3221_read_reg(INA3221_REG_DIE_ID, &debug->die_id);
    (void)ina3221_read_reg(INA3221_REG_CONFIG, &debug->config_reg);

    uint16_t u16 = 0;
    (void)ina3221_read_reg(INA3221_REG_CH1_BUS_V, &debug->ch1_bus_raw);
    (void)ina3221_read_reg(INA3221_REG_CH1_SHUNT_V, &u16);
    debug->ch1_shunt_raw = (int16_t)u16;

    (void)ina3221_read_reg(INA3221_REG_CH2_BUS_V, &debug->ch2_bus_raw);
    (void)ina3221_read_reg(INA3221_REG_CH2_SHUNT_V, &u16);
    debug->ch2_shunt_raw = (int16_t)u16;

    (void)ina3221_read_reg(INA3221_REG_CH3_BUS_V, &debug->ch3_bus_raw);
    (void)ina3221_read_reg(INA3221_REG_CH3_SHUNT_V, &u16);
    debug->ch3_shunt_raw = (int16_t)u16;

    debug->ch1_mv = ina3221_calc_bus_mv(debug->ch1_bus_raw);
    debug->ch1_ma = ina3221_calc_shunt_ma(debug->ch1_shunt_raw, CONFIG_INA3221_CH1_SHUNT_MOHM);
    debug->ch2_mv = ina3221_calc_bus_mv(debug->ch2_bus_raw);
    debug->ch2_ma = ina3221_calc_shunt_ma(debug->ch2_shunt_raw, CONFIG_INA3221_CH2_SHUNT_MOHM);
    debug->ch3_mv = ina3221_calc_bus_mv(debug->ch3_bus_raw);
    debug->ch3_ma = ina3221_calc_shunt_ma(debug->ch3_shunt_raw, CONFIG_INA3221_CH3_SHUNT_MOHM);

    debug->i2c_ok = true;
    debug->id_ok = (debug->mfg_id == 0x5449U);
    if (!debug->id_ok) {
        snprintf(debug->last_error, sizeof(debug->last_error),
                 "invalid mfg id 0x%04X", debug->mfg_id);
    }

    memcpy(&g_ina_debug, debug, sizeof(*debug));
    return debug->i2c_ok;
}

#endif /* STARBRIDGE_HOST_TEST */
