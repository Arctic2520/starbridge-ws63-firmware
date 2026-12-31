/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Software (bit-bang) I2C driver for external SHT40 probe.
 *              Uses open-drain signaling on PIN_EXT_SHT40_SCL (default GPIO10)
 *              and PIN_EXT_SHT40_SDA (default GPIO12) per schematic CN1.
 */

#include "pinctrl.h"
#include "gpio.h"
#include "soc_osal.h"
#include "common_def.h"
#include "board_bmh63_pins.h"
#include "soft_i2c.h"

#if defined(BOARD_HAS_EXTERNAL_SHT40) && BOARD_HAS_EXTERNAL_SHT40

static void soft_i2c_delay(void)
{
    for (volatile uint32_t i = 0; i < 50; i++) {
        __asm__ volatile("nop");
    }
}

static void soft_i2c_sda_release(void)
{
    uapi_gpio_set_dir(PIN_EXT_SHT40_SDA, GPIO_DIRECTION_INPUT);
}

static void soft_i2c_sda_low(void)
{
    uapi_gpio_set_dir(PIN_EXT_SHT40_SDA, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_EXT_SHT40_SDA, GPIO_LEVEL_LOW);
}

static void soft_i2c_scl_release(void)
{
    uapi_gpio_set_dir(PIN_EXT_SHT40_SCL, GPIO_DIRECTION_INPUT);
}

static void soft_i2c_scl_low(void)
{
    uapi_gpio_set_dir(PIN_EXT_SHT40_SCL, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_EXT_SHT40_SCL, GPIO_LEVEL_LOW);
}

static uint8_t soft_i2c_sda_read(void)
{
    soft_i2c_sda_release();
    soft_i2c_delay();
    return (uapi_gpio_get_val(PIN_EXT_SHT40_SDA) == GPIO_LEVEL_HIGH) ? 1U : 0U;
}

static void soft_i2c_start(void)
{
    soft_i2c_sda_release();
    soft_i2c_scl_release();
    soft_i2c_delay();
    soft_i2c_sda_low();
    soft_i2c_delay();
    soft_i2c_scl_low();
}

static void soft_i2c_stop(void)
{
    soft_i2c_sda_low();
    soft_i2c_scl_release();
    soft_i2c_delay();
    soft_i2c_sda_release();
    soft_i2c_delay();
}

static void soft_i2c_write_bit(uint8_t bit)
{
    if (bit) {
        soft_i2c_sda_release();
    } else {
        soft_i2c_sda_low();
    }
    soft_i2c_delay();
    soft_i2c_scl_release();
    soft_i2c_delay();
    soft_i2c_scl_low();
    soft_i2c_delay();
}

static uint8_t soft_i2c_read_bit(void)
{
    soft_i2c_sda_release();
    soft_i2c_delay();
    soft_i2c_scl_release();
    soft_i2c_delay();
    uint8_t bit = soft_i2c_sda_read();
    soft_i2c_scl_low();
    soft_i2c_delay();
    return bit;
}

static bool soft_i2c_write_byte(uint8_t byte)
{
    for (uint8_t i = 0; i < 8; i++) {
        soft_i2c_write_bit((byte & 0x80U) ? 1U : 0U);
        byte <<= 1;
    }

    soft_i2c_sda_release();
    soft_i2c_delay();
    soft_i2c_scl_release();
    soft_i2c_delay();
    bool ack = (uapi_gpio_get_val(PIN_EXT_SHT40_SDA) == GPIO_LEVEL_LOW);
    soft_i2c_scl_low();
    soft_i2c_delay();
    return ack;
}

static uint8_t soft_i2c_read_byte(bool send_ack)
{
    uint8_t byte = 0;
    soft_i2c_sda_release();

    for (uint8_t i = 0; i < 8; i++) {
        byte <<= 1;
        byte |= soft_i2c_read_bit();
    }

    if (send_ack) {
        soft_i2c_sda_low();
    } else {
        soft_i2c_sda_release();
    }
    soft_i2c_delay();
    soft_i2c_scl_release();
    soft_i2c_delay();
    soft_i2c_scl_low();
    soft_i2c_delay();
    soft_i2c_sda_release();

    return byte;
}

void soft_i2c_bus_recover(void)
{
    soft_i2c_sda_release();
    for (int i = 0; i < 9; i++) {
        soft_i2c_scl_low();
        soft_i2c_delay();
        soft_i2c_scl_release();
        soft_i2c_delay();
    }
    soft_i2c_stop();
    osal_printk("[SOFT_I2C] Bus recovery completed.\r\n");
}

void soft_i2c_init(void)
{
    uapi_pin_set_mode(PIN_EXT_SHT40_SCL, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(PIN_EXT_SHT40_SCL, PIN_PULL_TYPE_DISABLE);

    uapi_pin_set_mode(PIN_EXT_SHT40_SDA, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(PIN_EXT_SHT40_SDA, PIN_PULL_TYPE_DISABLE);

    soft_i2c_scl_release();
    soft_i2c_sda_release();

    osal_printk("[SOFT_I2C] Initialized open-drain mode (SCL=GPIO%d, SDA=GPIO%d).\r\n",
                (int)PIN_EXT_SHT40_SCL, (int)PIN_EXT_SHT40_SDA);

    soft_i2c_bus_recover();
}

bool soft_i2c_write(uint8_t dev_addr, const uint8_t *data, uint8_t len)
{
    soft_i2c_start();
    if (!soft_i2c_write_byte((uint8_t)((dev_addr << 1) | 0x00U))) {
        soft_i2c_stop();
        return false;
    }
    for (uint8_t i = 0; i < len; i++) {
        if (!soft_i2c_write_byte(data[i])) {
            soft_i2c_stop();
            return false;
        }
    }
    soft_i2c_stop();
    return true;
}

bool soft_i2c_read(uint8_t dev_addr, uint8_t *data, uint8_t len)
{
    soft_i2c_start();
    if (!soft_i2c_write_byte((uint8_t)((dev_addr << 1) | 0x01U))) {
        soft_i2c_stop();
        return false;
    }
    for (uint8_t i = 0; i < len; i++) {
        data[i] = soft_i2c_read_byte(i < (uint8_t)(len - 1));
    }
    soft_i2c_stop();
    return true;
}

bool soft_i2c_write_read(uint8_t dev_addr, uint8_t cmd, uint8_t *data, uint8_t len)
{
    soft_i2c_start();
    if (!soft_i2c_write_byte((uint8_t)((dev_addr << 1) | 0x00U)) ||
        !soft_i2c_write_byte(cmd)) {
        soft_i2c_stop();
        return false;
    }
    soft_i2c_start();
    if (!soft_i2c_write_byte((uint8_t)((dev_addr << 1) | 0x01U))) {
        soft_i2c_stop();
        return false;
    }
    for (uint8_t i = 0; i < len; i++) {
        data[i] = soft_i2c_read_byte(i < (uint8_t)(len - 1));
    }
    soft_i2c_stop();
    return true;
}

#endif /* BOARD_HAS_EXTERNAL_SHT40 */
