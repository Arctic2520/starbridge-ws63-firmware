/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: INA3221 three-channel power monitor driver header.
 */

#ifndef INA3221_H
#define INA3221_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Data Structures
 * ============================================================================ */

typedef struct {
    bool valid;               /* true if latest read succeeded */
    float dc_bus_v;           /* CH1: DC input bus voltage (V) */
    float dc_current_a;       /* CH1: DC input current (A) */
    float ups_bus_v;          /* CH2: UPS input bus voltage (V) */
    float ups_current_a;      /* CH2: UPS input current (A) */
    float sys3v3_v;           /* CH3: 3.3V system bus voltage (V) */
    float sys3v3_current_a;   /* CH3: 3.3V system current (A) */
    bool dc_present;          /* DC input present (voltage > threshold) */
    bool ups_present;         /* UPS input present (voltage > threshold) */
    bool using_dc;            /* Currently powered by DC */
    bool using_ups;           /* Currently powered by UPS */
} power_status_t;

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
    INA_MODE_REALTIME_ALERT = 0,  /* Continuous measurement, alerts enabled, 1s read */
    INA_MODE_PERIODIC_LOG = 1,    /* Periodic: power-down, wake every 30-60s, sample, sleep again */
} ina_work_mode_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize INA3221 on internal I2C bus.
 */
void ina3221_init(void);

/**
 * @brief Read all power channels.
 * @param status Output structure filled with power readings.
 * @return true on success, false on I2C error.
 */
bool ina3221_read(power_status_t *status);

/**
 * @brief Set work mode.
 */
void ina3221_set_work_mode(ina_work_mode_t mode);

/**
 * @brief Get current work mode.
 */
ina_work_mode_t ina3221_get_work_mode(void);

/**
 * @brief Enable/disable INA alert GPIO interrupts.
 */
void ina3221_alert_interrupt_init(void);

/**
 * @brief Process pending alert events (called from sensor task).
 *        Reads INA3221 status if an alert flag was set by ISR.
 */
void ina3221_process_alert_events(void);

/**
 * @brief Get the latest power status pointer.
 */
const power_status_t *ina3221_get_latest_status(void);

/**
 * @brief Get cached debug info (updated during init/read).
 */
bool ina3221_get_debug_info(ina3221_debug_t *debug);

/**
 * @brief Read all registers fresh for debug panel display.
 */
bool ina3221_read_raw_debug(ina3221_debug_t *debug);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* INA3221_H */
