/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Unified sensor manager — periodic INA3221, SHT40, and BMI270
 *              polling with mutex-protected telemetry snapshots.
 */

#include <string.h>
#include "soc_osal.h"
#include "osal_mutex.h"
#include "common_def.h"
#include "tcxo.h"
#include "board_bmh63_pins.h"
#include "sensor_manager.h"

#ifndef CONFIG_SENSOR_INA_PERIOD_MS
#define CONFIG_SENSOR_INA_PERIOD_MS      1000
#endif
#ifndef CONFIG_SENSOR_SHT40_PERIOD_MS
#define CONFIG_SENSOR_SHT40_PERIOD_MS    30000
#endif
#ifndef CONFIG_SENSOR_BMI270_PERIOD_MS
#define CONFIG_SENSOR_BMI270_PERIOD_MS   1000
#endif

static system_status_t g_sys_status = { 0 };
static osal_mutex g_status_mutex;
static bool g_mutex_ready = false;

static void status_lock(void)
{
    if (g_mutex_ready) {
        (void)osal_mutex_lock(&g_status_mutex);
    }
}

static void status_unlock(void)
{
    if (g_mutex_ready) {
        osal_mutex_unlock(&g_status_mutex);
    }
}

void sensor_manager_init(void)
{
    memset(&g_sys_status, 0, sizeof(g_sys_status));
    if (!g_mutex_ready && osal_mutex_init(&g_status_mutex) == OSAL_SUCCESS) {
        g_mutex_ready = true;
    }
    osal_printk("[SENSOR_MGR] Initialized.\r\n");
}

bool sensor_manager_get_status_snapshot(system_status_t *out_status)
{
    if (out_status == NULL) {
        return false;
    }
    status_lock();
    memcpy(out_status, &g_sys_status, sizeof(*out_status));
    status_unlock();
    return true;
}

const system_status_t *sensor_manager_get_status(void)
{
    return &g_sys_status;
}

void sensor_manager_set_fault(uint32_t fault_bit)
{
    status_lock();
    uint32_t prev = g_sys_status.fault_flags;
    g_sys_status.fault_flags |= fault_bit;
    uint32_t curr = g_sys_status.fault_flags;
    status_unlock();

    if (prev != curr) {
        osal_printk("[SENSOR_MGR] Fault set: 0x%08X -> 0x%08X\r\n", fault_bit, curr);
    }
}

void sensor_manager_clear_fault(uint32_t fault_bit)
{
    status_lock();
    uint32_t prev = g_sys_status.fault_flags;
    g_sys_status.fault_flags &= ~fault_bit;
    uint32_t curr = g_sys_status.fault_flags;
    status_unlock();

    if (prev != curr) {
        osal_printk("[SENSOR_MGR] Fault cleared: 0x%08X -> 0x%08X\r\n", fault_bit, curr);
    }
}

uint32_t sensor_manager_get_faults(void)
{
    status_lock();
    uint32_t flags = g_sys_status.fault_flags;
    status_unlock();
    return flags;
}

void sensor_manager_update_last_cmd(uint32_t cmd_seq, uint8_t cmd_type)
{
    status_lock();
    g_sys_status.last_cmd_seq = cmd_seq;
    g_sys_status.last_cmd_type = cmd_type;
    status_unlock();
}

void sensor_manager_update_remote_light_state(uint8_t state)
{
    status_lock();
    g_sys_status.remote_light_state = state;
    status_unlock();
}

void sensor_manager_update_remote_ack_seq(uint32_t ack_seq)
{
    status_lock();
    g_sys_status.remote_last_ack_seq = ack_seq;
    status_unlock();
}

void sensor_manager_update_sle_state(uint8_t state)
{
    status_lock();
    g_sys_status.sle_state = state;
    status_unlock();
}

void sensor_manager_update_wifi_state(uint8_t state)
{
    status_lock();
    g_sys_status.wifi_state = state;
    status_unlock();
}

void *sensor_manager_task(const char *arg)
{
    unused(arg);

    osal_printk("[SENSOR_MGR] Task started.\r\n");

    const uint32_t base_period_ms = (CONFIG_SENSOR_INA_PERIOD_MS > 0) ? CONFIG_SENSOR_INA_PERIOD_MS : 1000U;
    const uint32_t sht40_div = (CONFIG_SENSOR_SHT40_PERIOD_MS > base_period_ms)
                               ? (CONFIG_SENSOR_SHT40_PERIOD_MS / base_period_ms) : 1U;
    const uint32_t bmi270_div = (CONFIG_SENSOR_BMI270_PERIOD_MS > base_period_ms)
                                ? (CONFIG_SENSOR_BMI270_PERIOD_MS / base_period_ms) : 1U;

    uint32_t sht40_tick = 0;
    uint32_t bmi270_tick = 0;
    uint32_t loop_count = 0;

    while (1) {
        loop_count++;
        uint32_t now_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);

        ina3221_process_alert_events();

        power_status_t power;
        bool power_ok = ina3221_read(&power);

        bool do_sht40 = (sht40_tick == 0);
        const env_status_t *env = NULL;
        if (do_sht40) {
            sht40_update_env_status();
            env = sht40_get_env_status();
        }
        sht40_tick = (sht40_tick + 1U >= sht40_div) ? 0U : (sht40_tick + 1U);

        bool do_bmi = (bmi270_tick == 0);
        imu_status_t imu;
        bool imu_ok = false;
        if (do_bmi) {
            imu_ok = bmi270_port_read(&imu);
            if (imu_ok) {
                sensor_manager_clear_fault(FAULT_BMI270);
            } else {
                sensor_manager_set_fault(FAULT_BMI270);
            }
        }
        bmi270_tick = (bmi270_tick + 1U >= bmi270_div) ? 0U : (bmi270_tick + 1U);

        /* Commit readings atomically under status lock */
        status_lock();
        g_sys_status.uptime_ms = now_ms;
        if (power_ok) {
            memcpy(&g_sys_status.power, &power, sizeof(power));
        } else {
            memset(&g_sys_status.power, 0, sizeof(g_sys_status.power));
        }
        if (do_sht40 && env != NULL) {
            memcpy(&g_sys_status.env, env, sizeof(*env));
        }
        if (do_bmi) {
            if (imu_ok) {
                memcpy(&g_sys_status.imu, &imu, sizeof(imu));
            } else {
                memset(&g_sys_status.imu, 0, sizeof(g_sys_status.imu));
            }
        }
        system_status_t snap = g_sys_status;
        status_unlock();

        if ((loop_count % 60U) == 0U) {
            int32_t dc_mv = (int32_t)(snap.power.dc_bus_v * 1000.0f);
            int32_t ups_mv = (int32_t)(snap.power.ups_bus_v * 1000.0f);
            int32_t temp_x10 = (int32_t)(snap.env.internal_temp_c * 10.0f);
            int32_t rh_x10 = (int32_t)(snap.env.internal_rh * 10.0f);

            osal_printk("[SENSOR_MGR] Heartbeat: faults=0x%08X uptime=%us "
                        "ch1=%ldmV ch2=%ldmV temp=%ld.%ldC rh=%ld.%ld%% "
                        "acc_z=%dmg light=%u last_cmd=%u\r\n",
                        snap.fault_flags,
                        (unsigned int)(snap.uptime_ms / 1000U),
                        (long)dc_mv,
                        (long)ups_mv,
                        (long)(temp_x10 / 10), (long)(temp_x10 < 0 ? -(temp_x10 % 10) : (temp_x10 % 10)),
                        (long)(rh_x10 / 10), (long)(rh_x10 < 0 ? -(rh_x10 % 10) : (rh_x10 % 10)),
                        snap.imu.acc_z_mg,
                        (unsigned int)snap.remote_light_state,
                        (unsigned int)snap.last_cmd_seq);
        }

        osal_msleep(base_period_ms);
    }

    return NULL;
}
