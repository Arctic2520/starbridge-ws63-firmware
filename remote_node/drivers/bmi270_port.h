/**
 * BMI270 IMU sensor port driver header.
 * Uses Bosch official bmi2/bmi270 driver internally.
 * Rename to bmi270_port_init/read to avoid conflict with Bosch bmi270_init().
 */
#ifndef BMI270_PORT_H
#define BMI270_PORT_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* IMU data struct — unchanged API for sensor_manager */
typedef struct {
    bool valid;
    int16_t acc_x_mg;
    int16_t acc_y_mg;
    int16_t acc_z_mg;
    int16_t gyro_x_mdps;
    int16_t gyro_y_mdps;
    int16_t gyro_z_mdps;
    bool motion_detected;
    bool shock_detected;
} imu_status_t;

/* BMI270 Debug struct */
typedef struct {
    bool probe_ok;
    bool fully_initialized;
    bool data_valid;
    uint8_t chip_id;
    uint8_t i2c_addr;
    uint8_t internal_status;
    int last_rslt;
    int last_i2c_ret;
    int16_t acc_x_mg;
    int16_t acc_y_mg;
    int16_t acc_z_mg;
    int16_t gyro_x_mdps;
    int16_t gyro_y_mdps;
    int16_t gyro_z_mdps;
    char last_error[96];
} bmi270_debug_t;

/* Renamed to avoid conflict with Bosch bmi270_init() */
bool bmi270_port_init(void);
bool bmi270_port_read(imu_status_t *imu);
bool bmi270_is_probe_ok(void);
bool bmi270_is_fully_initialized(void);
bool bmi270_get_debug_info(bmi270_debug_t *debug);

#ifdef __cplusplus
}
#endif

#endif
