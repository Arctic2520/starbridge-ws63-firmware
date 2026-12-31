/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SHT40 temperature/humidity sensor driver header.
 *              Supports internal (HW I2C1) and optional external (SW I2C) buses.
 */

#ifndef SHT40_H
#define SHT40_H

#include <stdint.h>
#include <stdbool.h>
#include "sensor_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SHT40_BUS_INTERNAL = 0,
    SHT40_BUS_EXTERNAL = 1,
} sht40_bus_t;

/* SHT4x I2C commands */
#define SHT40_CMD_MEASURE_HIGH_PRECISION  0xFD
#define SHT40_CMD_MEASURE_MED_PRECISION   0xF6
#define SHT40_CMD_MEASURE_LOW_PRECISION   0xE0
#define SHT40_CMD_READ_SERIAL             0x89
#define SHT40_CMD_SOFT_RESET              0x94

/* SHT4x timing (ms) */
#define SHT40_MEASURE_DURATION_MS_HIGH    9
#define SHT40_MEASURE_DURATION_MS_MED     5
#define SHT40_MEASURE_DURATION_MS_LOW     2
#define SHT40_RESET_DURATION_MS           1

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

/* Pure CRC & frame parser helpers (unit-testable on host) */
uint8_t sht40_crc8(const uint8_t *data, uint8_t len);
bool sht40_parse_raw_frame(const uint8_t rx_buf[6], float *temperature_c, float *humidity_rh);
bool sht40_eval_condensation_risk(float internal_temp_c, float internal_rh,
                                  bool external_valid, float external_temp_c);

/* Hardware driver API */
void sht40_init_internal(void);
void sht40_init_external(void);
bool sht40_read(sht40_bus_t bus, float *temperature_c, float *humidity_rh);
const env_status_t *sht40_get_env_status(void);
bool sht40_check_condensation_risk(float internal_temp_c, float internal_rh,
                                   float external_temp_c, float external_rh);
void sht40_update_env_status(void);
bool sht40_get_debug_info(sht40_debug_t *debug);

#ifdef __cplusplus
}
#endif

#endif /* SHT40_H */
