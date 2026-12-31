/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Software (bit-bang) open-drain I2C driver for external SHT40 probe.
 */

#ifndef SOFT_I2C_H
#define SOFT_I2C_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void soft_i2c_init(void);
void soft_i2c_bus_recover(void);
bool soft_i2c_write(uint8_t dev_addr, const uint8_t *data, uint8_t len);
bool soft_i2c_read(uint8_t dev_addr, uint8_t *data, uint8_t len);
bool soft_i2c_write_read(uint8_t dev_addr, uint8_t cmd, uint8_t *data, uint8_t len);

#ifdef __cplusplus
}
#endif

#endif /* SOFT_I2C_H */
