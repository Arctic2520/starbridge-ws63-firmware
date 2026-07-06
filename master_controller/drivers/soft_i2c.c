/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Software (bit-bang) I2C driver for external SHT40.
 *              Uses GPIO bit-banging on GPIO10 (SCL) and GPIO02 (SDA).
 *              Implements true open-drain behavior:
 *                - LOW  = drive output LOW actively
 *                - HIGH = release bus (set pin to input, pulled up externally)
 */

#include "pinctrl.h"
#include "gpio.h"
#include "soc_osal.h"
#include "common_def.h"
#include "../board_bmh63_pins.h"
#include "soft_i2c.h"

/* ============================================================================
 * Bit-bang Timing
 * ============================================================================ */

/* Use simple delay loop for ~100kHz I2C timing.
 * For WS63 running at typical speed, a minimal delay function is sufficient. */

static void soft_i2c_delay(void)
{
    /* Approx 5us delay at typical core frequency */
    for (volatile uint32_t i = 0; i < 50; i++) {
        __asm__ volatile("nop");
    }
}

/* ============================================================================
 * Open-Drain GPIO Primitives
 *
 * Standard I2C open-drain:
 *   LOW  = set direction to OUTPUT, drive value LOW
 *   HIGH = set direction to INPUT (release bus, external pull-up pulls high)
 * ============================================================================ */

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
    /* Release SDA (input mode) so slave can drive the line */
    soft_i2c_sda_release();
    soft_i2c_delay();
    return (uapi_gpio_get_val(PIN_EXT_SHT40_SDA) == GPIO_LEVEL_HIGH) ? 1 : 0;
}

/* ============================================================================
 * I2C Protocol Primitives
 * ============================================================================ */

static void soft_i2c_start(void)
{
    /* START: SDA high→low while SCL is high */
    soft_i2c_sda_release();
    soft_i2c_scl_release();
    soft_i2c_delay();
    soft_i2c_sda_low();
    soft_i2c_delay();
    soft_i2c_scl_low();
}

static void soft_i2c_stop(void)
{
    /* STOP: SDA low→high while SCL is high */
    soft_i2c_sda_low();
    soft_i2c_scl_release();
    soft_i2c_delay();
    soft_i2c_sda_release();
    soft_i2c_delay();
}

static bool soft_i2c_write_bit(uint8_t bit)
{
    if (bit) {
        soft_i2c_sda_release();
    } else {
        soft_i2c_sda_low();
    }
    soft_i2c_delay();
    soft_i2c_scl_release();
    soft_i2c_delay();

    /* Sample during clock high period */
    soft_i2c_scl_low();
    soft_i2c_delay();
    return true;  /* ACK checking done in write_byte */
}

static uint8_t soft_i2c_read_bit(void)
{
    soft_i2c_sda_release();  /* Release bus (input mode for read) */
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
        soft_i2c_write_bit((byte & 0x80) ? 1 : 0);
        byte <<= 1;
    }

    /* Read ACK bit: release SDA for slave to drive ACK */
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
    /* Release SDA for reading */
    soft_i2c_sda_release();

    for (uint8_t i = 0; i < 8; i++) {
        byte <<= 1;
        byte |= soft_i2c_read_bit();
    }

    /* Send ACK/NACK */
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
    soft_i2c_sda_release();  /* Release bus */

    return byte;
}

/* ============================================================================
 * Bus Recovery
 * ============================================================================ */

void soft_i2c_bus_recover(void)
{
    /* Release SDA, then clock SCL up to 9 times to reset slave state machine.
     * After that, generate a STOP condition. */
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

/* ============================================================================
 * Public API
 * ============================================================================ */

void soft_i2c_init(void)
{
    /* Configure GPIO10 as open-drain for SCL */
    uapi_pin_set_mode(PIN_EXT_SHT40_SCL, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(PIN_EXT_SHT40_SCL, PIN_PULL_TYPE_DISABLE);

    /* Configure GPIO02 as open-drain for SDA */
    uapi_pin_set_mode(PIN_EXT_SHT40_SDA, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(PIN_EXT_SHT40_SDA, PIN_PULL_TYPE_DISABLE);

    /* Release both lines (input mode = high via external pull-up) */
    soft_i2c_scl_release();
    soft_i2c_sda_release();

    osal_printk("[SOFT_I2C] Initialized open-drain mode (SCL=GPIO10, SDA=GPIO02).\r\n");

    /* Recover bus in case slave is stuck */
    soft_i2c_bus_recover();
}

bool soft_i2c_write(uint8_t dev_addr, const uint8_t *data, uint8_t len)
{
    soft_i2c_start();

    /* Send device address (write mode: bit 0 = 0) */
    if (!soft_i2c_write_byte((dev_addr << 1) | 0x00)) {
        soft_i2c_stop();
        return false;
    }

    /* Send data bytes */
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

    /* Send device address (read mode: bit 0 = 1) */
    if (!soft_i2c_write_byte((dev_addr << 1) | 0x01)) {
        soft_i2c_stop();
        return false;
    }

    /* Read data bytes */
    for (uint8_t i = 0; i < len; i++) {
        bool send_ack = (i < (len - 1));
        data[i] = soft_i2c_read_byte(send_ack);
    }

    soft_i2c_stop();
    return true;
}

bool soft_i2c_write_read(uint8_t dev_addr, uint8_t cmd, uint8_t *data, uint8_t len)
{
    soft_i2c_start();

    /* Send device address (write mode) */
    if (!soft_i2c_write_byte((dev_addr << 1) | 0x00)) {
        soft_i2c_stop();
        return false;
    }

    /* Send command byte */
    if (!soft_i2c_write_byte(cmd)) {
        soft_i2c_stop();
        return false;
    }

    /* Repeated start */
    soft_i2c_start();

    /* Send device address (read mode) */
    if (!soft_i2c_write_byte((dev_addr << 1) | 0x01)) {
        soft_i2c_stop();
        return false;
    }

    /* Read data bytes */
    for (uint8_t i = 0; i < len; i++) {
        bool send_ack = (i < (len - 1));
        data[i] = soft_i2c_read_byte(send_ack);
    }

    soft_i2c_stop();
    return true;
}
