/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Sensor manager for peripheral_LED (simplified).
 *              Tracks fault flags and system status.
 *              Periodically reads INA3221, SHT40, BMI270, and charger GPIOs.
 */

#include <string.h>
#include <stdio.h>
#include "soc_osal.h"
#include "tcxo.h"
#include "sensor_manager.h"
#include "../board_bmh63_pins.h"
#include "pinctrl.h"
#include "gpio.h"

/* ============================================================================
 * Sampling Periods (can be overridden by Kconfig)
 * ============================================================================ */
#ifndef CONFIG_SENSOR_INA_PERIOD_MS
#define CONFIG_SENSOR_INA_PERIOD_MS      1000
#endif
#ifndef CONFIG_SENSOR_SHT40_PERIOD_MS
#define CONFIG_SENSOR_SHT40_PERIOD_MS    30000
#endif
#ifndef CONFIG_SENSOR_BMI270_PERIOD_MS
#define CONFIG_SENSOR_BMI270_PERIOD_MS   1000
#endif

/* ============================================================================
 * Static State
 * ============================================================================ */
static system_status_t g_status;

/* ============================================================================
 * Public API
 * ============================================================================ */

void sensor_manager_init(void)
{
    memset(&g_status, 0, sizeof(g_status));
    g_status.sle_state = SLE_STATE_OFF;
    g_status.wifi_state = WIFI_STATE_OFF;
    osal_printk("[SENSOR] Manager initialized.\r\n");
}

system_status_t *sensor_manager_get_status(void)
{
    return &g_status;
}

void sensor_manager_set_fault(uint32_t fault_bit)
{
    g_status.fault_flags |= fault_bit;
}

void sensor_manager_clear_fault(uint32_t fault_bit)
{
    g_status.fault_flags &= ~fault_bit;
}

uint32_t sensor_manager_get_faults(void)
{
    return g_status.fault_flags;
}

void sensor_manager_update_last_cmd(uint32_t cmd_seq, uint8_t cmd_type)
{
    g_status.last_cmd_seq = cmd_seq;
    g_status.last_cmd_type = cmd_type;
}

void sensor_manager_update_remote_light_state(uint8_t state)
{
    g_status.remote_light_state = state;
}

void sensor_manager_update_remote_ack_seq(uint32_t ack_seq)
{
    g_status.remote_last_ack_seq = ack_seq;
}

void sensor_manager_update_sle_state(uint8_t state)
{
    g_status.sle_state = state;
}

void sensor_manager_update_wifi_state(uint8_t state)
{
    g_status.wifi_state = state;
}

/* ============================================================================
 * Sensor Task
 * ============================================================================ */

void *sensor_manager_task(const char *arg)
{
    unused(arg);

    osal_printk("[SENSOR] Task started.\r\n");
    osal_msleep(1000);

    uint32_t sht40_tick = 0;
    uint32_t loop_count = 0;
    const uint32_t sht40_div =
        (CONFIG_SENSOR_SHT40_PERIOD_MS > CONFIG_SENSOR_INA_PERIOD_MS) ?
        (CONFIG_SENSOR_SHT40_PERIOD_MS / CONFIG_SENSOR_INA_PERIOD_MS) : 1;

    while (1) {
        loop_count++;

        /* --- 0. Update uptime from TCXO --- */
        g_status.uptime_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);

        /* --- 1. Process INA3221 alert events. Do not do I2C in ISR. --- */
        ina3221_process_alert_events();

        /* --- 2. Read INA3221 power data every sensor cycle. --- */
        power_status_t power;
        if (ina3221_read(&power)) {
            memcpy(&g_status.power, &power, sizeof(power));
            sensor_manager_clear_fault(FAULT_INA3221);
        } else {
            memset(&g_status.power, 0, sizeof(g_status.power));
            g_status.power.valid = false;
            sensor_manager_set_fault(FAULT_INA3221);
        }

        /* --- 3. Read internal SHT40 less frequently. --- */
        if (sht40_tick == 0) {
            sht40_update_env_status();
            const env_status_t *env = sht40_get_env_status();
            if (env != NULL) {
                memcpy(&g_status.env, env, sizeof(*env));
            }
        }
        sht40_tick++;
        if (sht40_tick >= sht40_div) {
            sht40_tick = 0;
        }

        /* --- 4. Read BMI270 IMU data every sensor cycle. --- */
        imu_status_t imu;
        if (bmi270_port_read(&imu)) {
            memcpy(&g_status.imu, &imu, sizeof(imu));
            sensor_manager_clear_fault(FAULT_BMI270);
        } else {
            bmi270_debug_t dbg;
            memset(&dbg, 0, sizeof(dbg));
            (void)bmi270_get_debug_info(&dbg);

            memset(&g_status.imu, 0, sizeof(g_status.imu));
            g_status.imu.valid = false;
            sensor_manager_set_fault(FAULT_BMI270);
        }

        /* --- 5. Periodic heartbeat log. --- */
        if ((loop_count % 60U) == 0U) {
            int32_t dc_mv = (int32_t)(g_status.power.dc_bus_v * 1000.0f);
            int32_t ups_mv = (int32_t)(g_status.power.ups_bus_v * 1000.0f);
            int32_t temp_x10 = (int32_t)(g_status.env.internal_temp_c * 10.0f);
            int32_t rh_x10 = (int32_t)(g_status.env.internal_rh * 10.0f);

            osal_printk("[SENSOR] Heartbeat: faults=0x%08X uptime=%us "
                        "dc=%ldmV ups=%ldmV temp=%ld.%ldC rh=%ld.%ld%% "
                        "acc_z=%dmg led=%u last_cmd=%u\r\n",
                        g_status.fault_flags,
                        (unsigned int)(g_status.uptime_ms / 1000U),
                        (long)dc_mv,
                        (long)ups_mv,
                        (long)(temp_x10 / 10), (long)(temp_x10 < 0 ? -(temp_x10 % 10) : (temp_x10 % 10)),
                        (long)(rh_x10 / 10), (long)(rh_x10 < 0 ? -(rh_x10 % 10) : (rh_x10 % 10)),
                        g_status.imu.acc_z_mg,
                        (unsigned int)g_status.remote_light_state,
                        (unsigned int)g_status.last_cmd_seq);
        }

        osal_msleep(CONFIG_SENSOR_INA_PERIOD_MS);
    }

    return NULL;
}




