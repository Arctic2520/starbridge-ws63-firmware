/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: INA3221 three-channel power monitor driver header.
 */

#ifndef INA3221_H
#define INA3221_H

#include <stdint.h>
#include <stdbool.h>
#include "sensor_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * INA3221 Debug Structure (for web debug panel)
 * ============================================================================ */
typedef struct {
    bool i2c_ok;
    bool id_ok;
    uint16_t mfg_id;
    uint16_t die_id;
    uint16_t config_reg;

    uint16_t ch1_bus_raw;
    int16_t ch1_shunt_raw;
    uint16_t ch2_bus_raw;
    int16_t ch2_shunt_raw;
    uint16_t ch3_bus_raw;
    int16_t ch3_shunt_raw;

    int32_t ch1_mv;
    int32_t ch1_ma;
    int32_t ch2_mv;
    int32_t ch2_ma;
    int32_t ch3_mv;
    int32_t ch3_ma;

    int last_i2c_ret;
    char last_error[64];
} ina3221_debug_t;

typedef enum {
    INA_MODE_REALTIME_ALERT = 0,
    INA_MODE_PERIODIC_LOG = 1,
} ina_work_mode_t;

/* ============================================================================
 * Pure Register Conversion Helpers (unit-testable on host)
 * ============================================================================ */
int32_t ina3221_calc_bus_mv(uint16_t bus_raw);
int32_t ina3221_calc_shunt_ma(int16_t shunt_raw, uint32_t shunt_mohm);
float ina3221_calc_current_a(int16_t shunt_raw, uint32_t shunt_mohm);
float ina3221_calc_bus_v(uint16_t bus_raw);

/* ============================================================================
 * Hardware Driver API
 * ============================================================================ */
void ina3221_init(void);
bool ina3221_read(power_status_t *status);
void ina3221_set_work_mode(ina_work_mode_t mode);
ina_work_mode_t ina3221_get_work_mode(void);
void ina3221_alert_interrupt_init(void);
void ina3221_process_alert_events(void);
const power_status_t *ina3221_get_latest_status(void);
bool ina3221_get_debug_info(ina3221_debug_t *debug);
bool ina3221_read_raw_debug(ina3221_debug_t *debug);

#ifdef __cplusplus
}
#endif

#endif /* INA3221_H */
