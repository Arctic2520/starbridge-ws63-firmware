/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: INA3221 three-channel power monitor driver.
 *              Communicates via internal I2C bus at address 0x40.
 *              Corrected config register bitfield, bus voltage conversion,
 *              12V threshold values, and ISR flag-only pattern.
 */

#include "pinctrl.h"
#include "gpio.h"
#include "i2c.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include <string.h>
#include <stdio.h>
#include "../board_bmh63_pins.h"
#include "ina3221.h"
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
#define INA3221_REG_SHUNT_V_SUM     0x0D
#define INA3221_REG_SHUNT_V_SUM_LMT 0x0E
#define INA3221_REG_MASK_ENABLE     0x0F
#define INA3221_REG_PWR_VALID_H_LMT 0x10
#define INA3221_REG_PWR_VALID_L_LMT 0x11
#define INA3221_REG_MFG_ID          0xFE
#define INA3221_REG_DIE_ID          0xFF

/* ============================================================================
 * INA3221 Configuration Register Bit Definitions
 *
 * Based on INA3221 datasheet:
 *   Bit 15:    Reset
 *   Bits 14-12: Channel enable (CH1=bit14, CH2=bit13, CH3=bit12)
 *   Bits 11-9:  Averaging mode
 *   Bits 8-6:   Bus voltage conversion time
 *   Bits 5-3:   Shunt voltage conversion time
 *   Bits 2-0:   Operating mode
 * ============================================================================ */

#define INA3221_CONFIG_RST          0x8000

#define INA3221_CONFIG_CH1_EN       (1U << 14)
#define INA3221_CONFIG_CH2_EN       (1U << 13)
#define INA3221_CONFIG_CH3_EN       (1U << 12)

/* Averaging: 100 = 128 samples (verify against datasheet) */
#define INA3221_CONFIG_AVG_128      (0x04U << 9)

/* Conversion times: 100 = 1.1ms (verify against datasheet) */
#define INA3221_CONFIG_VBUS_CT_1100US (0x04U << 6)
#define INA3221_CONFIG_VSH_CT_1100US  (0x04U << 3)

/* Operating modes */
#define INA3221_CONFIG_MODE_POWERDOWN       0x00U
#define INA3221_CONFIG_MODE_SHUNT_BUS_TRIG  0x03U
#define INA3221_CONFIG_MODE_SHUNT_BUS_CONT  0x07U

/* Full-scale shunt voltage: 163.84 mV, LSB = 40 uV */
#define INA3221_SHUNT_LSB_UV        40U

/* ============================================================================
 * Shunt Resistor Fallback Defaults
 *
 * CH1: DC input,    20mΩ
 * CH2: UPS input,   20mΩ
 * CH3: 3.3V system, 50mΩ
 *
 * These #ifndef guards allow compilation even if Kconfig does not export them.
 * ============================================================================ */
#ifndef CONFIG_INA3221_CH1_SHUNT_MOHM
#define CONFIG_INA3221_CH1_SHUNT_MOHM 20
#endif

#ifndef CONFIG_INA3221_CH2_SHUNT_MOHM
#define CONFIG_INA3221_CH2_SHUNT_MOHM 20
#endif

#ifndef CONFIG_INA3221_CH3_SHUNT_MOHM
#define CONFIG_INA3221_CH3_SHUNT_MOHM 50
#endif

/* ============================================================================
 * Thresholds for 12V DC / UPS System
 * ============================================================================ */
#define INA3221_DC_PRESENT_MV       10000   /* DC present if > 10.0V */
#define INA3221_DC_LOW_MV           10500   /* DC low warning < 10.5V */

#define INA3221_UPS_PRESENT_MV      10000   /* UPS present if > 10.0V */
#define INA3221_UPS_LOW_MV          10500   /* UPS low warning < 10.5V */

#define INA3221_SYS3V3_LOW_MV       3100    /* 3.3V low warning < 3.1V */
#define INA3221_SYS3V3_HIGH_MV      3600    /* 3.3V high warning > 3.6V */

/* ============================================================================
 * Static State
 * ============================================================================ */
static power_status_t g_power_status = { 0 };
static ina_work_mode_t g_work_mode = INA_MODE_REALTIME_ALERT;
static bool g_initialized = false;
static ina3221_debug_t g_ina_debug = { 0 };

/* Alert event flags (set in ISR, processed in sensor task) */
static volatile bool g_ina_warn_event = false;
static volatile bool g_ina_crit_event = false;

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

static errcode_t ina3221_write_reg(uint8_t reg, uint16_t value)
{
    i2c_data_t data = { 0 };
    uint8_t tx_buf[3];

    tx_buf[0] = reg;
    tx_buf[1] = (uint8_t)((value >> 8) & 0xFF);
    tx_buf[2] = (uint8_t)(value & 0xFF);

    data.send_buf = tx_buf;
    data.send_len = 3;
    data.receive_buf = NULL;
    data.receive_len = 0;

    return uapi_i2c_master_write(I2C_BUS_INNER, INA3221_ADDR, &data);
}

static errcode_t ina3221_read_reg(uint8_t reg, uint16_t *value)
{
    if (value == NULL) return ERRCODE_FAIL;

    uint8_t rx_buf[2] = {0};
    *value = 0;

    i2c_data_t data = { 0 };
    data.send_buf = &reg;
    data.send_len = 1;
    data.receive_buf = rx_buf;
    data.receive_len = 2;

    errcode_t ret = uapi_i2c_master_writeread(I2C_BUS_INNER, INA3221_ADDR, &data);
    g_ina_debug.last_i2c_ret = (int)ret;

    if (ret == ERRCODE_SUCC) {
        *value = ((uint16_t)rx_buf[0] << 8) | (uint16_t)rx_buf[1];
    }
    return ret;
}

/* Convert shunt voltage register value to current.
 * INA3221 stores the signed shunt sample in bits [15:3]; bits [2:0] are
 * reserved. The 13-bit sample LSB is 40 uV. The register value is always a
 * multiple of 8, so division avoids implementation-defined right shift of a
 * negative signed integer. */
static float shunt_uv_to_current_a(int16_t shunt_raw, uint32_t shunt_mohm)
{
    int32_t shunt_counts = (int32_t)shunt_raw / 8;
    int32_t shunt_uv = shunt_counts * (int32_t)INA3221_SHUNT_LSB_UV;
    float current_a = (float)shunt_uv / (float)(shunt_mohm * 1000UL);
    return current_a;
}

/* Convert bus voltage raw value to volts.
 * INA3221 bus voltage register uses bits [15:3] for the voltage value,
 * with bit 3 = LSB = 8 mV.  So we must right-shift by 3 before multiplying. */
static float bus_raw_to_voltage(uint16_t raw)
{
    /* Right-shift 3 bits per INA3221 datasheet (bits [15:3] are valid data) */
    uint16_t value = (raw >> 3);
    /* LSB = 8 mV */
    return (float)value * 0.008f;
}

/* Read a single channel: shunt voltage + bus voltage */
static bool ina3221_read_channel(uint8_t shunt_reg, uint8_t bus_reg,
                                  float *current_a, float *bus_v,
                                  uint32_t shunt_mohm)
{
    uint16_t raw;

    if (ina3221_read_reg(shunt_reg, &raw) != ERRCODE_SUCC) {
        return false;
    }
    int16_t shunt_raw = (int16_t)raw;
    *current_a = shunt_uv_to_current_a(shunt_raw, shunt_mohm);

    if (ina3221_read_reg(bus_reg, &raw) != ERRCODE_SUCC) {
        return false;
    }
    *bus_v = bus_raw_to_voltage(raw);

    return true;
}

/* ============================================================================
 * Alert GPIO Interrupt Callbacks (flag-only, no I2C in ISR!)
 * ============================================================================ */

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
    uint16_t reg_val;

    /* Reset the device */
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

    /* Configure: all 3 channels enabled, 128x averaging,
     * 1.1ms bus conversion time, 1.1ms shunt conversion time,
     * continuous shunt + bus measurement */
    uint16_t config =
        INA3221_CONFIG_CH1_EN |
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

    /* Set alert limits for each channel (max limits = disabled for now) */
    ina3221_write_reg(INA3221_REG_CH1_WARN_LIMIT, 0x7FFF);
    ina3221_write_reg(INA3221_REG_CH2_WARN_LIMIT, 0x7FFF);
    ina3221_write_reg(INA3221_REG_CH3_WARN_LIMIT, 0x7FFF);

    /* Verify by reading manufacturer ID and DIE ID */
    memset(&g_ina_debug, 0, sizeof(g_ina_debug));
    ret = ina3221_read_reg(INA3221_REG_MFG_ID, &reg_val);
    if (ret == ERRCODE_SUCC) {
        g_ina_debug.mfg_id = reg_val;
        g_ina_debug.i2c_ok = true;
        osal_printk("[INA3221] Initialized, MFG ID: 0x%04X\r\n", reg_val);
    } else {
        g_ina_debug.i2c_ok = false;
        g_ina_debug.last_i2c_ret = (int)ret;
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error), "read mfg id failed");
        osal_printk("[INA3221] Init MFG ID read failed ret=%d, continuing.\r\n", (int)ret);
    }

    uint16_t die_val = 0;
    if (ina3221_read_reg(INA3221_REG_DIE_ID, &die_val) == ERRCODE_SUCC) {
        g_ina_debug.die_id = die_val;
    }
    ina3221_read_reg(INA3221_REG_CONFIG, &g_ina_debug.config_reg);

    /* Check ID validity */
    g_ina_debug.id_ok = (g_ina_debug.mfg_id == 0x5449);
    if (g_ina_debug.id_ok) {
        sensor_manager_clear_fault(FAULT_INA3221);
    } else {
        sensor_manager_set_fault(FAULT_INA3221);
    }

    /* Initialize alert GPIO interrupts */
    ina3221_alert_interrupt_init();

    g_initialized = true;
    g_work_mode = INA_MODE_REALTIME_ALERT;
}

bool ina3221_read(power_status_t *status)
{
    if (!g_initialized || status == NULL) {
        if (status != NULL) {
            memset(status, 0, sizeof(*status));
            status->valid = false;
        }
        sensor_manager_set_fault(FAULT_INA3221);
        return false;
    }
    memset(status, 0, sizeof(*status));

    /* Fast MFG_ID check — skip all readings if chip identity is wrong */
    if (!g_ina_debug.id_ok) {
        sensor_manager_set_fault(FAULT_INA3221);
        status->valid = false;
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error),
                 "mfg id invalid 0x%04X", g_ina_debug.mfg_id);
        return false;
    }

    /* Read CH1: DC Input */
    bool ch1_ok = ina3221_read_channel(
        INA3221_REG_CH1_SHUNT_V, INA3221_REG_CH1_BUS_V,
        &status->dc_current_a, &status->dc_bus_v,
        CONFIG_INA3221_CH1_SHUNT_MOHM);

    /* Read CH2: UPS Input */
    bool ch2_ok = ina3221_read_channel(
        INA3221_REG_CH2_SHUNT_V, INA3221_REG_CH2_BUS_V,
        &status->ups_current_a, &status->ups_bus_v,
        CONFIG_INA3221_CH2_SHUNT_MOHM);

    /* Read CH3: 3.3V System */
    bool ch3_ok = ina3221_read_channel(
        INA3221_REG_CH3_SHUNT_V, INA3221_REG_CH3_BUS_V,
        &status->sys3v3_current_a, &status->sys3v3_v,
        CONFIG_INA3221_CH3_SHUNT_MOHM);

    status->valid = (ch1_ok && ch2_ok && ch3_ok);
    if (status->valid) {
        sensor_manager_clear_fault(FAULT_INA3221);
    } else {
        sensor_manager_set_fault(FAULT_INA3221);
    }

    /* Only evaluate thresholds when data is valid */
    if (status->valid) {
        status->dc_present = (status->dc_bus_v > 10.0f);
        status->ups_present = (status->ups_bus_v > 10.0f);
        status->using_dc = status->dc_present && (status->dc_current_a > 0.02f);
        status->using_ups = status->ups_present && (status->ups_current_a > 0.02f);

        if (status->sys3v3_v < 3.1f || status->sys3v3_v > 3.6f)
            sensor_manager_set_fault(FAULT_SYS3V3_LOW);
        else
            sensor_manager_clear_fault(FAULT_SYS3V3_LOW);

        if (status->dc_present && status->dc_bus_v < 10.5f)
            sensor_manager_set_fault(FAULT_DC_LOW);
        else
            sensor_manager_clear_fault(FAULT_DC_LOW);

        if (status->ups_present && status->ups_bus_v < 10.5f)
            sensor_manager_set_fault(FAULT_UPS_LOW);
        else
            sensor_manager_clear_fault(FAULT_UPS_LOW);
    } else {
        /* Power sensor invalid — clear all voltage threshold faults (they are bogus) */
        sensor_manager_clear_fault(FAULT_SYS3V3_LOW);
        sensor_manager_clear_fault(FAULT_DC_LOW);
        sensor_manager_clear_fault(FAULT_UPS_LOW);
        snprintf(g_ina_debug.last_error, sizeof(g_ina_debug.last_error),
                 "channel read failed ch1=%d ch2=%d ch3=%d", (int)ch1_ok, (int)ch2_ok, (int)ch3_ok);
    }

    memcpy(&g_power_status, status, sizeof(*status));
    return status->valid;
}

void ina3221_process_alert_events(void)
{
    /* Save flags BEFORE clearing so the log shows the actual event */
    bool warn = g_ina_warn_event;
    bool crit = g_ina_crit_event;

    if (!warn && !crit) {
        return;
    }

    g_ina_warn_event = false;
    g_ina_crit_event = false;

    osal_printk("[INA3221] Alert event: warn=%d crit=%d\r\n",
                (int)warn, (int)crit);

    power_status_t status;
    if (ina3221_read(&status)) {
        /*
         * Currently set a unified power-over-current fault.
         * Future: differentiate under-voltage vs over-current based on status fields.
         */
        sensor_manager_set_fault(FAULT_POWER_OVER_CURRENT);
    } else {
        osal_printk("[INA3221] Alert read status failed.\r\n");
    }
}

void ina3221_set_work_mode(ina_work_mode_t mode)
{
    if (!g_initialized) return;

    uint16_t config;
    if (mode == INA_MODE_REALTIME_ALERT) {
        config = INA3221_CONFIG_CH1_EN |
                 INA3221_CONFIG_CH2_EN |
                 INA3221_CONFIG_CH3_EN |
                 INA3221_CONFIG_AVG_128 |
                 INA3221_CONFIG_VBUS_CT_1100US |
                 INA3221_CONFIG_VSH_CT_1100US |
                 INA3221_CONFIG_MODE_SHUNT_BUS_CONT;
    } else {
        /* Power-down mode between readings */
        config = INA3221_CONFIG_CH1_EN |
                 INA3221_CONFIG_CH2_EN |
                 INA3221_CONFIG_CH3_EN |
                 INA3221_CONFIG_AVG_128 |
                 INA3221_CONFIG_VBUS_CT_1100US |
                 INA3221_CONFIG_VSH_CT_1100US |
                 INA3221_CONFIG_MODE_POWERDOWN;
    }
    ina3221_write_reg(INA3221_REG_CONFIG, config);
    g_work_mode = mode;
    osal_printk("[INA3221] Work mode: %s\r\n",
        (mode == INA_MODE_REALTIME_ALERT) ? "Realtime+Alert" : "Periodic Log");
}

ina_work_mode_t ina3221_get_work_mode(void)
{
    return g_work_mode;
}

void ina3221_alert_interrupt_init(void)
{
    /* WARNING pin - GPIO13, falling edge interrupt */
    uapi_pin_set_mode(PIN_INA_WARN, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_WARN, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_WARN, PIN_PULL_TYPE_UP);
    uapi_gpio_register_isr_func(PIN_INA_WARN, 2, ina_warn_callback);

    /* CRITICAL pin - GPIO14, falling edge interrupt */
    uapi_pin_set_mode(PIN_INA_CRIT, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_CRIT, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_CRIT, PIN_PULL_TYPE_UP);
    uapi_gpio_register_isr_func(PIN_INA_CRIT, 2, ina_crit_callback);

    osal_printk("[INA3221] Alert interrupts initialized.\r\n");
}

const power_status_t *ina3221_get_latest_status(void)
{
    return &g_power_status;
}

/* ============================================================================
 * Debug API
 * ============================================================================ */

/* Raw register conversion helpers for debug display */
static int32_t ina3221_bus_raw_to_mv(uint16_t raw)
{
    uint16_t value = (raw >> 3);
    return (int32_t)value * 8;  /* LSB = 8 mV */
}

static int32_t ina3221_shunt_raw_to_ma(int16_t raw, uint32_t shunt_mohm)
{
    int32_t shunt_counts = (int32_t)raw / 8;
    int32_t shunt_uv = shunt_counts * (int32_t)INA3221_SHUNT_LSB_UV;
    /* uV / mOhm = mA. */
    return shunt_uv / (int32_t)shunt_mohm;
}

bool ina3221_get_debug_info(ina3221_debug_t *debug)
{
    if (debug == NULL) {
        return false;
    }
    *debug = g_ina_debug;
    return true;
}

bool ina3221_read_raw_debug(ina3221_debug_t *debug)
{
    if (debug == NULL) {
        return false;
    }
    memset(debug, 0, sizeof(*debug));

    if (ina3221_read_reg(INA3221_REG_MFG_ID, &debug->mfg_id) != ERRCODE_SUCC) {
        debug->i2c_ok = false;
        snprintf(debug->last_error, sizeof(debug->last_error), "read mfg failed");
        debug->last_i2c_ret = -1;
        return false;
    }

    ina3221_read_reg(INA3221_REG_DIE_ID, &debug->die_id);
    ina3221_read_reg(INA3221_REG_CONFIG, &debug->config_reg);

    uint16_t u16 = 0;
    int16_t i16 = 0;

    ina3221_read_reg(INA3221_REG_CH1_BUS_V, &debug->ch1_bus_raw);
    ina3221_read_reg(INA3221_REG_CH1_SHUNT_V, &u16);
    debug->ch1_shunt_raw = (int16_t)u16;

    ina3221_read_reg(INA3221_REG_CH2_BUS_V, &debug->ch2_bus_raw);
    ina3221_read_reg(INA3221_REG_CH2_SHUNT_V, &u16);
    debug->ch2_shunt_raw = (int16_t)u16;

    ina3221_read_reg(INA3221_REG_CH3_BUS_V, &debug->ch3_bus_raw);
    ina3221_read_reg(INA3221_REG_CH3_SHUNT_V, &u16);
    debug->ch3_shunt_raw = (int16_t)u16;

    debug->ch1_mv = ina3221_bus_raw_to_mv(debug->ch1_bus_raw);
    debug->ch1_ma = ina3221_shunt_raw_to_ma(debug->ch1_shunt_raw, CONFIG_INA3221_CH1_SHUNT_MOHM);
    debug->ch2_mv = ina3221_bus_raw_to_mv(debug->ch2_bus_raw);
    debug->ch2_ma = ina3221_shunt_raw_to_ma(debug->ch2_shunt_raw, CONFIG_INA3221_CH2_SHUNT_MOHM);
    debug->ch3_mv = ina3221_bus_raw_to_mv(debug->ch3_bus_raw);
    debug->ch3_ma = ina3221_shunt_raw_to_ma(debug->ch3_shunt_raw, CONFIG_INA3221_CH3_SHUNT_MOHM);

    debug->i2c_ok = true;
    debug->id_ok = (debug->mfg_id == 0x5449);

    if (!debug->id_ok) {
        snprintf(debug->last_error, sizeof(debug->last_error), "invalid mfg id 0x%04X", debug->mfg_id);
    }

    (void)i16; /* suppress unused */
    memcpy(&g_ina_debug, debug, sizeof(*debug));
    return debug->i2c_ok;
}

