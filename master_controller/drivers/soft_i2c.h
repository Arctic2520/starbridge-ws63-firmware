/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Software (bit-bang) I2C driver for external SHT40.
 *              Uses GPIO bit-banging because external SHT40 shares address
 *              0x44 with internal SHT40 and cannot be on the same bus.
 */

#ifndef SOFT_I2C_H
#define SOFT_I2C_H

#include <stdint.h>
#include <stdbool.h>
#include "../board_bmh63_pins.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize software I2C on external SHT40 pins.
 *        SCL = GPIO10, SDA = GPIO02.
 */
void soft_i2c_init(void);

/**
 * @brief Write data to a device on the software I2C bus.
 * @param dev_addr 7-bit I2C device address.
 * @param data     Pointer to data buffer.
 * @param len      Number of bytes to write.
 * @return true on success (ACK received).
 */
bool soft_i2c_write(uint8_t dev_addr, const uint8_t *data, uint8_t len);

/**
 * @brief Read data from a device on the software I2C bus.
 * @param dev_addr 7-bit I2C device address.
 * @param data     Pointer to receive buffer.
 * @param len      Number of bytes to read.
 * @return true on success.
 */
bool soft_i2c_read(uint8_t dev_addr, uint8_t *data, uint8_t len);

/**
 * @brief Write command then read data (combined transaction).
 * @param dev_addr 7-bit I2C device address.
 * @param cmd      1-byte command to send.
 * @param data     Pointer to receive buffer.
 * @param len      Number of bytes to read.
 * @return true on success.
 */
bool soft_i2c_write_read(uint8_t dev_addr, uint8_t cmd, uint8_t *data, uint8_t len);

/**
 * @brief Recover I2C bus if slave is stuck.
 *        Clocks SCL up to 9 times then sends STOP condition.
 *        Called automatically at end of soft_i2c_init().
 */
void soft_i2c_bus_recover(void);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* SOFT_I2C_H */
