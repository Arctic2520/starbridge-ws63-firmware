/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Sensor manager - periodic sensor reading and fault management.
 *              Orchestrates INA3221, SHT40, and BMI270 readings.
 *              No GNSS/timebase dependency. Uptime derived from TCXO.
 */

#include "soc_osal.h"
#include "common_def.h"
#include "tcxo.h"
#include <string.h>
#include "../board_bmh63_pins.h"
#include "sensor_manager.h"
#include "ina3221.h"
#include "sht40.h"
#include "bmi270_port.h"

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
 * Global System Status
 * ============================================================================ */
static system_status_t g_sys_status = { 0 };

/* ============================================================================
 * Public API
 * ============================================================================ */

void sensor_manager_init(void)
{
    memset(&g_sys_status, 0, sizeof(g_sys_status));
    osal_printk("[SENSOR_MGR] Initialized (no GNSS/timebase).\r\n");
}

system_status_t *sensor_manager_get_status(void)
{
    return &g_sys_status;
}

void sensor_manager_set_fault(uint32_t fault_bit)
{
    uint32_t prev = g_sys_status.fault_flags;
    g_sys_status.fault_flags |= fault_bit;
    if (prev != g_sys_status.fault_flags) {
        osal_printk("[SENSOR_MGR] Fault set: 0x%08X -> 0x%08X\r\n",
                    fault_bit, g_sys_status.fault_flags);
    }
}

void sensor_manager_clear_fault(uint32_t fault_bit)
{
    uint32_t prev = g_sys_status.fault_flags;
    g_sys_status.fault_flags &= ~fault_bit;
    if (prev != g_sys_status.fault_flags) {
        osal_printk("[SENSOR_MGR] Fault cleared: 0x%08X -> 0x%08X\r\n",
                    fault_bit, g_sys_status.fault_flags);
    }
}

uint32_t sensor_manager_get_faults(void)
{
    return g_sys_status.fault_flags;
}

void sensor_manager_update_last_cmd(uint32_t cmd_seq, uint8_t cmd_type)
{
    g_sys_status.last_cmd_seq = cmd_seq;
    g_sys_status.last_cmd_type = cmd_type;
}

void sensor_manager_update_remote_light_state(uint8_t state)
{
    g_sys_status.remote_light_state = state;
}

void sensor_manager_update_remote_ack_seq(uint32_t ack_seq)
{
    g_sys_status.remote_last_ack_seq = ack_seq;
}

void sensor_manager_update_sle_state(uint8_t state)
{
    g_sys_status.sle_state = state;
}

void sensor_manager_update_wifi_state(uint8_t state)
{
    g_sys_status.wifi_state = state;
}

/* ============================================================================
 * Sensor Manager Task
 * ============================================================================ */

void *sensor_manager_task(const char *arg)
{
    unused(arg);

    osal_printk("[SENSOR_MGR] Task started.\r\n");

    uint32_t sht40_tick = 0;
    uint32_t loop_count = 0;

    while (1) {
        loop_count++;

        /* --- 0. Update uptime from TCXO --- */
        g_sys_status.uptime_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);

        /* --- 1. Process INA3221 alert events --- */
        ina3221_process_alert_events();

        /* --- 2. Read INA3221 (every 1s) --- */
        power_status_t power;
        if (ina3221_read(&power)) {
            memcpy(&g_sys_status.power, &power, sizeof(power));
        }

        /* --- 3. Read SHT40 (every 30s) --- */
        if (sht40_tick == 0) {
            sht40_update_env_status();
            const env_status_t *env = sht40_get_env_status();
            if (env != NULL) {
                memcpy(&g_sys_status.env, env, sizeof(*env));
            }
        }
        sht40_tick++;
        if (sht40_tick >= (CONFIG_SENSOR_SHT40_PERIOD_MS / CONFIG_SENSOR_INA_PERIOD_MS)) {
            sht40_tick = 0;
        }

        /* --- 4. Read BMI270 (every 1s) --- */
        imu_status_t imu;
        if (bmi270_port_read(&imu)) {
            memcpy(&g_sys_status.imu, &imu, sizeof(imu));
            sensor_manager_clear_fault(FAULT_BMI270);
        } else {
            bmi270_debug_t dbg;
            bmi270_get_debug_info(&dbg);

            if (!dbg.probe_ok) {
                /* CHIP_ID not read → hardware/I2C issue */
                sensor_manager_set_fault(FAULT_BMI270);
            } else if (!dbg.fully_initialized) {
                /* chip ok but config not loaded → keep fault for visibility */
                memset(&g_sys_status.imu, 0, sizeof(g_sys_status.imu));
                g_sys_status.imu.valid = false;
                sensor_manager_set_fault(FAULT_BMI270);
            } else {
                /* init ok but read failed */
                sensor_manager_set_fault(FAULT_BMI270);
            }
        }

        /* --- 5. Periodic heartbeat log (every 60 loops = ~60s) --- */
        if ((loop_count % 60) == 0) {
            int32_t dc_mv = (int32_t)(g_sys_status.power.dc_bus_v * 1000.0f);
            int32_t ups_mv = (int32_t)(g_sys_status.power.ups_bus_v * 1000.0f);
            int32_t temp_x10 = (int32_t)(g_sys_status.env.internal_temp_c * 10.0f);
            int32_t rh_x10 = (int32_t)(g_sys_status.env.internal_rh * 10.0f);

            osal_printk("[SENSOR_MGR] Heartbeat: faults=0x%08X, uptime=%us, "
                        "dc=%ldmV, ups=%ldmV, "
                        "temp_int=%ld.%ldC, rh_int=%ld.%ld%%, acc_z=%dmg, "
                        "remote_light=%d, last_cmd=%u\r\n",
                        g_sys_status.fault_flags,
                        (unsigned int)(g_sys_status.uptime_ms / 1000),
                        (long)dc_mv,
                        (long)ups_mv,
                        (long)(temp_x10 / 10), (long)(temp_x10 < 0 ? -(temp_x10 % 10) : (temp_x10 % 10)),
                        (long)(rh_x10 / 10), (long)(rh_x10 < 0 ? -(rh_x10 % 10) : (rh_x10 % 10)),
                        g_sys_status.imu.acc_z_mg,
                        (int)g_sys_status.remote_light_state,
                        (unsigned int)g_sys_status.last_cmd_seq);
        }

        /* Sleep until next sensor cycle */
        osal_msleep(CONFIG_SENSOR_INA_PERIOD_MS);
    }

    return NULL;
}
