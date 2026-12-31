/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: I2C port adapter for Bosch BMI270 driver on WS63.
 */
#ifndef BMI270_WS63_PORT_H
#define BMI270_WS63_PORT_H

#include <stdint.h>
#include "bmi2.h"
#include "i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t dev_addr;
    uint8_t bus;
} bmi270_ws63_intf_t;

extern bmi270_ws63_intf_t g_bmi270_intf;

BMI2_INTF_RETURN_TYPE bmi270_ws63_i2c_read(uint8_t reg_addr,
                                           uint8_t *reg_data, uint32_t len, void *intf_ptr);
BMI2_INTF_RETURN_TYPE bmi270_ws63_i2c_write(uint8_t reg_addr,
                                            const uint8_t *reg_data, uint32_t len, void *intf_ptr);
void bmi270_ws63_delay_us(uint32_t period, void *intf_ptr);

#ifdef __cplusplus
}
#endif

#endif /* BMI270_WS63_PORT_H */
