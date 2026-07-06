/**
 * BMI270 IMU port driver — Bosch official bmi2/bmi270 backend.
 * Probes measured receiver-board address 0x69 first, then 0x68 fallback;
 * loads config file, checks internal_status, enables accel+gyro.
 */
#include <stdio.h>
#include <string.h>
#include "pinctrl.h"
#include "i2c.h"
#include "soc_osal.h"
#include "errcode.h"
#include "tcxo.h"
#include "../board_bmh63_pins.h"
#include "bmi270_port.h"
#include "bmi270_bosch/bmi2.h"
#include "bmi270_bosch/bmi270.h"
#include "bmi270_bosch/bmi270_ws63_port.h"
#include "sensor_manager.h"

/* Bosch driver globals */
static struct bmi2_dev g_bmi270_dev;
static struct bmi2_sens_config g_bmi270_cfg[2];
static struct bmi2_sens_data g_bmi270_sens_data;
static bmi270_debug_t g_bmi_debug;

extern const uint8_t bmi270_config_file[];

/* ============================================================================
 * Probe helpers
 * ============================================================================ */
static bool bmi270_try_probe_addr(uint8_t addr, uint8_t *chip_id_out)
{
    uint8_t chip_id = 0;
    g_bmi270_intf.dev_addr = addr;
    g_bmi270_intf.bus = 1;

    BMI2_INTF_RETURN_TYPE ret = bmi270_ws63_i2c_read(0x00, &chip_id, 1, &g_bmi270_intf);
    if (chip_id_out) *chip_id_out = chip_id;

    return (ret == BMI2_INTF_RET_SUCCESS && chip_id == 0x24);
}

/* ============================================================================
 * Public API
 * ============================================================================ */
bool bmi270_port_init(void)
{
    memset(&g_bmi270_dev, 0, sizeof(g_bmi270_dev));
    memset(&g_bmi_debug, 0, sizeof(g_bmi_debug));

    uint8_t chip_id = 0;

    /* Receiver board measured 0x69 (SDO/SA0 effective HIGH).
     * Keep 0x68 fallback for board variants. */
    if (bmi270_try_probe_addr(0x69, &chip_id)) {
        g_bmi_debug.probe_ok = true;
        g_bmi_debug.i2c_addr = 0x69;
        g_bmi_debug.chip_id = chip_id;
    } else if (bmi270_try_probe_addr(0x68, &chip_id)) {
        g_bmi_debug.probe_ok = true;
        g_bmi_debug.i2c_addr = 0x68;
        g_bmi_debug.chip_id = chip_id;
    } else {
        g_bmi_debug.probe_ok = false;
        g_bmi_debug.fully_initialized = false;
        g_bmi_debug.data_valid = false;
        g_bmi_debug.chip_id = chip_id;
        snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error),
                 "chip id read fail at 0x69/0x68, last=0x%02X", chip_id);
        osal_printk("[BMI270] Probe failed: no valid chip id, last=0x%02X\r\n", chip_id);
        sensor_manager_set_fault(FAULT_BMI270);
        return false;
    }

    osal_printk("[BMI270] Probe OK addr=0x%02X chip_id=0x%02X\r\n",
                g_bmi_debug.i2c_addr, g_bmi_debug.chip_id);

    /* Mount Bosch driver callbacks */
    g_bmi270_intf.dev_addr = g_bmi_debug.i2c_addr;
    g_bmi270_intf.bus = 1;

    g_bmi270_dev.read = bmi270_ws63_i2c_read;
    g_bmi270_dev.write = bmi270_ws63_i2c_write;
    g_bmi270_dev.delay_us = bmi270_ws63_delay_us;
    g_bmi270_dev.intf = BMI2_I2C_INTF;
    g_bmi270_dev.read_write_len = 32;
    g_bmi270_dev.intf_ptr = &g_bmi270_intf;
    g_bmi270_dev.config_file_ptr = bmi270_config_file;

    int8_t rslt = bmi270_init(&g_bmi270_dev);
    g_bmi_debug.last_rslt = rslt;
    if (rslt != BMI2_OK) {
        g_bmi_debug.fully_initialized = false;
        snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error),
                 "bmi270_init failed rslt=%d", (int)rslt);
        osal_printk("[BMI270] bmi270_init failed rslt=%d\r\n", (int)rslt);
        sensor_manager_set_fault(FAULT_BMI270);
        return false;
    }

    /* Verify config file loaded */
    uint8_t internal_status = 0;
    rslt = bmi2_get_regs(0x21, &internal_status, 1, &g_bmi270_dev);
    g_bmi_debug.last_rslt = rslt;
    g_bmi_debug.internal_status = internal_status;

    osal_printk("[BMI270] Internal Status=0x%02X expected=0x01\r\n", internal_status);

    if (rslt != BMI2_OK || internal_status != 0x01) {
        g_bmi_debug.fully_initialized = false;
        snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error),
                 "config not loaded, status=0x%02X rslt=%d", internal_status, (int)rslt);
        sensor_manager_set_fault(FAULT_BMI270);
        return false;
    }

    /* Configure ACCEL: 200Hz ±8g */
    g_bmi270_cfg[0].type = BMI2_ACCEL;
    g_bmi270_cfg[0].cfg.acc.odr = BMI2_ACC_ODR_200HZ;
    g_bmi270_cfg[0].cfg.acc.range = BMI2_ACC_RANGE_8G;
    g_bmi270_cfg[0].cfg.acc.bwp = BMI2_ACC_OSR2_AVG2;
    g_bmi270_cfg[0].cfg.acc.filter_perf = BMI2_PERF_OPT_MODE;

    /* Configure GYRO: 400Hz ±2000dps */
    g_bmi270_cfg[1].type = BMI2_GYRO;
    g_bmi270_cfg[1].cfg.gyr.odr = BMI2_GYR_ODR_400HZ;
    g_bmi270_cfg[1].cfg.gyr.range = BMI2_GYR_RANGE_2000;
    g_bmi270_cfg[1].cfg.gyr.bwp = BMI2_GYR_NORMAL_MODE;
    g_bmi270_cfg[1].cfg.gyr.filter_perf = BMI2_PERF_OPT_MODE;

    rslt = bmi2_set_sensor_config(g_bmi270_cfg, 2, &g_bmi270_dev);
    g_bmi_debug.last_rslt = rslt;
    if (rslt != BMI2_OK) {
        g_bmi_debug.fully_initialized = false;
        snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error),
                 "set sensor config failed rslt=%d", (int)rslt);
        sensor_manager_set_fault(FAULT_BMI270);
        return false;
    }

    uint8_t sensor_list[2] = { BMI2_ACCEL, BMI2_GYRO };
    rslt = bmi2_sensor_enable(sensor_list, 2, &g_bmi270_dev);
    g_bmi_debug.last_rslt = rslt;
    if (rslt != BMI2_OK) {
        g_bmi_debug.fully_initialized = false;
        snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error),
                 "sensor enable failed rslt=%d", (int)rslt);
        sensor_manager_set_fault(FAULT_BMI270);
        return false;
    }

    bmi270_ws63_delay_us(20000, NULL);

    g_bmi_debug.fully_initialized = true;
    g_bmi_debug.data_valid = false;
    snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error), "ok");

    sensor_manager_clear_fault(FAULT_BMI270);
    osal_printk("[BMI270] Full init OK addr=0x%02X chip=0x%02X\r\n",
                g_bmi_debug.i2c_addr, g_bmi_debug.chip_id);
    return true;
}

bool bmi270_port_read(imu_status_t *imu)
{
    if (imu == NULL) return false;
    memset(imu, 0, sizeof(*imu));

    if (!g_bmi_debug.fully_initialized) {
        imu->valid = false;
        return false;
    }

    int8_t rslt = bmi2_get_sensor_data(&g_bmi270_sens_data, &g_bmi270_dev);
    g_bmi_debug.last_rslt = rslt;
    if (rslt != BMI2_OK) {
        g_bmi_debug.data_valid = false;
        snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error),
                 "get sensor data failed rslt=%d", (int)rslt);
        return false;
    }

    /* Convert: ±8g → mg: raw*1000/4096 */
    int32_t ax = ((int32_t)g_bmi270_sens_data.acc.x * 1000) / 4096;
    int32_t ay = ((int32_t)g_bmi270_sens_data.acc.y * 1000) / 4096;
    int32_t az = ((int32_t)g_bmi270_sens_data.acc.z * 1000) / 4096;

    /* Convert: ±2000dps → mdps: raw*2000000/32768 */
    int32_t gx = ((int32_t)g_bmi270_sens_data.gyr.x * 2000000) / 32768;
    int32_t gy = ((int32_t)g_bmi270_sens_data.gyr.y * 2000000) / 32768;
    int32_t gz = ((int32_t)g_bmi270_sens_data.gyr.z * 2000000) / 32768;

    imu->valid = true;
    imu->acc_x_mg = (int16_t)ax;
    imu->acc_y_mg = (int16_t)ay;
    imu->acc_z_mg = (int16_t)az;
    imu->gyro_x_mdps = (int16_t)gx;
    imu->gyro_y_mdps = (int16_t)gy;
    imu->gyro_z_mdps = (int16_t)gz;

    g_bmi_debug.data_valid = true;
    g_bmi_debug.acc_x_mg = imu->acc_x_mg;
    g_bmi_debug.acc_y_mg = imu->acc_y_mg;
    g_bmi_debug.acc_z_mg = imu->acc_z_mg;
    g_bmi_debug.gyro_x_mdps = imu->gyro_x_mdps;
    g_bmi_debug.gyro_y_mdps = imu->gyro_y_mdps;
    g_bmi_debug.gyro_z_mdps = imu->gyro_z_mdps;
    snprintf(g_bmi_debug.last_error, sizeof(g_bmi_debug.last_error), "ok");

    return true;
}

bool bmi270_is_probe_ok(void)     { return g_bmi_debug.probe_ok; }
bool bmi270_is_fully_initialized(void) { return g_bmi_debug.fully_initialized; }

bool bmi270_get_debug_info(bmi270_debug_t *debug)
{
    if (debug == NULL) return false;
    *debug = g_bmi_debug;
    return true;
}
