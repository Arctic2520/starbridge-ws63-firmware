/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Board self-test module for total_control.
 *              Performs hardware verification at boot.
 *              No GNSS/PPS tests — GNSS subsystem has been removed.
 */

#include "pinctrl.h"
#include "gpio.h"
#include "i2c.h"
#include "tcxo.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include <string.h>
#include "../board_bmh63_pins.h"
#include "board_self_test.h"
#include "ina3221.h"
#include "sht40.h"
#include "bmi270_port.h"
#include "trigger_output.h"
#include "sensor_manager.h"

/* ============================================================================
 * Test: GPIO Safe State
 * ============================================================================ */

static void test_gpio_safe_state(void)
{
    bool ok = true;

    /* Check CAM_TRIG default low */
    gpio_level_t cam = uapi_gpio_get_val(PIN_CAM_TRIG);
    if (cam != GPIO_LEVEL_LOW) {
        osal_printk("[SELFTEST] WARN: CAM_TRIG not LOW at boot\r\n");
        ok = false;
    }

    /* Check LIGHT_TRIG default low */
    gpio_level_t light = uapi_gpio_get_val(PIN_LIGHT_TRIG);
    if (light != GPIO_LEVEL_LOW) {
        osal_printk("[SELFTEST] WARN: LIGHT_TRIG not LOW at boot\r\n");
        ok = false;
    }

    if (ok) {
        osal_printk("[SELFTEST] GPIO_SAFE_STATE OK\r\n");
    }
}

/* ============================================================================
 * Test: Internal I2C Bus — Targeted Probe
 *
 * Only probes known addresses to avoid disturbing unknown devices.
 *   0x40 = INA3221
 *   0x44 = internal SHT40
 *   0x68 = BMI270
 * ============================================================================ */

static bool test_i2c_probe_addr(uint8_t addr)
{
    i2c_data_t data = { 0 };
    uint8_t dummy = 0;
    data.send_buf = &dummy;
    data.send_len = 0;  /* Zero-length: just send address + R/W bit */
    data.receive_buf = NULL;
    data.receive_len = 0;

    errcode_t ret = uapi_i2c_master_write(I2C_BUS_INNER, addr, &data);
    return (ret == ERRCODE_SUCC);
}

static void test_i2c_scan(void)
{
    osal_printk("[SELFTEST][I2C] Probing target addresses...\r\n");

    /* Probe INA3221 at 0x40 */
    if (test_i2c_probe_addr(INA3221_ADDR)) {
        osal_printk("[SELFTEST][I2C] INA3221 0x40 OK\r\n");
    } else {
        osal_printk("[SELFTEST][I2C] FAIL: INA3221 0x40 not found\r\n");
    }

    /* Probe SHT40 at 0x44 */
    if (test_i2c_probe_addr(SHT40_ADDR)) {
        osal_printk("[SELFTEST][I2C] SHT40 0x44 OK\r\n");
    } else {
        osal_printk("[SELFTEST][I2C] FAIL: SHT40 0x44 not found\r\n");
    }

    /* Probe BMI270 at 0x68 */
    if (test_i2c_probe_addr(BMI270_ADDR)) {
        osal_printk("[SELFTEST][I2C] BMI270 0x68 OK\r\n");
    } else {
        osal_printk("[SELFTEST][I2C] WARN: BMI270 0x68 not found (may not be populated)\r\n");
    }
}

/* ============================================================================
 * Test: INA3221
 * ============================================================================ */

static void test_ina3221(void)
{
    /* Read manufacturer ID and die ID via direct I2C */
    uint16_t mfg_id = 0, die_id = 0;

    i2c_data_t data = { 0 };
    uint8_t reg = 0xFE;
    uint8_t rx[2];

    data.send_buf = &reg;
    data.send_len = 1;
    data.receive_buf = rx;
    data.receive_len = 2;
    errcode_t ret = uapi_i2c_master_read(I2C_BUS_INNER, INA3221_ADDR, &data);
    if (ret == ERRCODE_SUCC) {
        mfg_id = ((uint16_t)rx[0] << 8) | rx[1];
    }

    reg = 0xFF;
    data.send_buf = &reg;
    data.send_len = 1;
    data.receive_buf = rx;
    data.receive_len = 2;
    ret = uapi_i2c_master_read(I2C_BUS_INNER, INA3221_ADDR, &data);
    if (ret == ERRCODE_SUCC) {
        die_id = ((uint16_t)rx[0] << 8) | rx[1];
    }

    osal_printk("[SELFTEST][INA3221] MFG=0x%04X DIE=0x%04X\r\n", mfg_id, die_id);

    /* Read power status */
    power_status_t power;
    if (ina3221_read(&power)) {
        int32_t dc_mv = (int32_t)(power.dc_bus_v * 1000.0f);
        int32_t dc_ma = (int32_t)(power.dc_current_a * 1000.0f);
        int32_t ups_mv = (int32_t)(power.ups_bus_v * 1000.0f);
        int32_t ups_ma = (int32_t)(power.ups_current_a * 1000.0f);
        int32_t sys_mv = (int32_t)(power.sys3v3_v * 1000.0f);
        int32_t sys_ma = (int32_t)(power.sys3v3_current_a * 1000.0f);

        osal_printk("[SELFTEST][INA3221] OK DC=%ldmV I=%ldmA UPS=%ldmV I=%ldmA SYS=%ldmV I=%ldmA\r\n",
                    (long)dc_mv, (long)dc_ma,
                    (long)ups_mv, (long)ups_ma,
                    (long)sys_mv, (long)sys_ma);
    } else {
        osal_printk("[SELFTEST][INA3221] WARN: read failed\r\n");
    }

    /* Check if MFG_ID matches expected (TI = 0x5449) */
    if (mfg_id != 0x5449 && mfg_id != 0x0000) {
        osal_printk("[SELFTEST][INA3221] WARN: unexpected MFG_ID\r\n");
    }
}

/* ============================================================================
 * Test: SHT40 (Internal + External)
 * ============================================================================ */

static void test_sht40(void)
{
    float temp, rh;

    /* Internal SHT40 */
    if (sht40_read(SHT40_BUS_INTERNAL, &temp, &rh)) {
        int32_t t_x100 = (int32_t)(temp * 100.0f);
        int32_t r_x100 = (int32_t)(rh * 100.0f);
        osal_printk("[SELFTEST][SHT40-IN] OK T=%ld.%02ldC RH=%ld.%02ld%%\r\n",
                    (long)(t_x100 / 100), (long)(t_x100 < 0 ? -(t_x100 % 100) : (t_x100 % 100)),
                    (long)(r_x100 / 100), (long)(r_x100 < 0 ? -(r_x100 % 100) : (r_x100 % 100)));
    } else {
        osal_printk("[SELFTEST][SHT40-IN] FAIL read failed\r\n");
    }

    /* External SHT40 */
    if (sht40_read(SHT40_BUS_EXTERNAL, &temp, &rh)) {
        int32_t t_x100 = (int32_t)(temp * 100.0f);
        int32_t r_x100 = (int32_t)(rh * 100.0f);
        osal_printk("[SELFTEST][SHT40-OUT] OK T=%ld.%02ldC RH=%ld.%02ld%%\r\n",
                    (long)(t_x100 / 100), (long)(t_x100 < 0 ? -(t_x100 % 100) : (t_x100 % 100)),
                    (long)(r_x100 / 100), (long)(r_x100 < 0 ? -(r_x100 % 100) : (r_x100 % 100)));
    } else {
        osal_printk("[SELFTEST][SHT40-OUT] WARN not connected or read failed\r\n");
    }
}

/* ============================================================================
 * Test: BMI270 Chip ID
 * ============================================================================ */

static void test_bmi270(void)
{
    /* BMI270 now uses Bosch official driver. Probe only checks CHIP_ID. */
    bmi270_debug_t dbg;
    if (bmi270_get_debug_info(&dbg) && dbg.probe_ok) {
        osal_printk("[SELFTEST][BMI270] OK chip_id=0x%02X addr=0x%02X, fully_init=%s\r\n",
                    dbg.chip_id, dbg.i2c_addr,
                    dbg.fully_initialized ? "true" : "false");
    } else {
        osal_printk("[SELFTEST][BMI270] WARN not detected (may not be populated)\r\n");
    }
}

/* ============================================================================
 * Test: Trigger Output
 * ============================================================================ */

static void test_trigger(void)
{
    /* Generate a 1ms simultaneous pulse on both outputs for scope verification */
    trigger_output_now(1000, 1000, 0);
    osal_printk("[SELFTEST][TRIGGER] Local pulse generated, check scope on CAM_TRIG/LIGHT_TRIG\r\n");
}

/* ============================================================================
 * Main Self-Test Entry
 * ============================================================================ */

void board_self_test(void)
{
    osal_printk("\r\n[SELFTEST] ========================================\r\n");
    osal_printk("[SELFTEST] Start (without GNSS)\r\n");
    osal_printk("[SELFTEST] ========================================\r\n");

    /* 1. GPIO safe state */
    test_gpio_safe_state();

    /* 2. I2C bus scan */
    test_i2c_scan();

    /* 3. INA3221 test */
    test_ina3221();

    /* 4. SHT40 test (internal + external) */
    test_sht40();

    /* 5. BMI270 chip ID */
    test_bmi270();

    /* 6. Trigger output test */
    test_trigger();

    osal_printk("[SELFTEST] ========================================\r\n");
    osal_printk("[SELFTEST] Done\r\n");
    osal_printk("[SELFTEST] ========================================\r\n\r\n");
}
