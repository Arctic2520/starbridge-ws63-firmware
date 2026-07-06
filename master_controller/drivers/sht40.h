/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SHT40 temperature/humidity sensor driver header.
 *              Supports both internal (HW I2C) and external (SW I2C) buses.
 */

#ifndef SHT40_H
#define SHT40_H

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

typedef enum {
    SHT40_BUS_INTERNAL = 0,  /* Hardware I2C (I2C1) */
    SHT40_BUS_EXTERNAL = 1,  /* Software I2C (GPIO bit-bang) */
} sht40_bus_t;

typedef struct {
    float internal_temp_c;     /* Internal SHT40 temperature (Celsius) */
    float internal_rh;         /* Internal SHT40 relative humidity (%) */
    float external_temp_c;     /* External SHT40 temperature (Celsius) */
    float external_rh;         /* External SHT40 relative humidity (%) */
    bool internal_valid;       /* Internal sensor reading valid */
    bool external_valid;       /* External sensor reading valid */
    bool condensation_risk;    /* Condensation risk detected */
} env_status_t;

/* ============================================================================
 * SHT40 Command Definitions
 * ============================================================================ */

/* SHT4x I2C commands */
#define SHT40_CMD_MEASURE_HIGH_PRECISION  0xFD
#define SHT40_CMD_MEASURE_MED_PRECISION   0xF6
#define SHT40_CMD_MEASURE_LOW_PRECISION   0xE0
#define SHT40_CMD_READ_SERIAL             0x89
#define SHT40_CMD_SOFT_RESET              0x94

/* SHT4x timing */
#define SHT40_MEASURE_DURATION_MS_HIGH    9
#define SHT40_MEASURE_DURATION_MS_MED     5
#define SHT40_MEASURE_DURATION_MS_LOW     2
#define SHT40_RESET_DURATION_MS           1

/* ============================================================================
 * SHT40 Debug Structure (for web debug panel)
 * ============================================================================ */
typedef struct {
    bool internal_i2c_ok;
    bool internal_crc_ok;
    bool internal_valid;
    int32_t internal_temp_x100;
    int32_t internal_rh_x100;

    bool external_i2c_ok;
    bool external_crc_ok;
    bool external_valid;
    int32_t external_temp_x100;
    int32_t external_rh_x100;

    char internal_last_error[64];
    char external_last_error[64];
} sht40_debug_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize the internal SHT40 (on HW I2C bus).
 */
void sht40_init_internal(void);

/**
 * @brief Initialize the external SHT40 (on SW I2C bus).
 */
void sht40_init_external(void);

/**
 * @brief Read temperature and humidity from a specific SHT40 bus.
 * @param bus   Bus selector (internal or external).
 * @param temperature_c Output temperature in Celsius.
 * @param humidity_rh   Output relative humidity in percent.
 * @return true on success.
 */
bool sht40_read(sht40_bus_t bus, float *temperature_c, float *humidity_rh);

/**
 * @brief Get latest environment status.
 */
const env_status_t *sht40_get_env_status(void);

/**
 * @brief Check if given temperature/humidity indicates condensation risk.
 *        Uses simple dew point approximation.
 */
bool sht40_check_condensation_risk(float internal_temp_c, float internal_rh,
                                   float external_temp_c, float external_rh);

/**
 * @brief Update environment status by reading both sensors.
 *        Called periodically by sensor manager.
 */
void sht40_update_env_status(void);

/**
 * @brief Get SHT40 debug info for web panel display.
 */
bool sht40_get_debug_info(sht40_debug_t *debug);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SHT40_H */
