/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: I2C port adapter — read/write/delay callbacks for Bosch BMI270 driver.
 */
#include <stdio.h>
#include <string.h>
#include "i2c.h"
#include "tcxo.h"
#include "soc_osal.h"
#include "board_bmh63_pins.h"
#include "bmi270_ws63_port.h"

#ifndef BMI270_ADDR
#define BMI270_ADDR 0x68
#endif

bmi270_ws63_intf_t g_bmi270_intf = {
    .dev_addr = BMI270_ADDR,
    .bus = I2C_BUS_INNER,
};

static uint8_t g_port_write_buf[257];

BMI2_INTF_RETURN_TYPE bmi270_ws63_i2c_read(uint8_t reg_addr,
                                           uint8_t *reg_data, uint32_t len, void *intf_ptr)
{
    if (reg_data == NULL || intf_ptr == NULL || len == 0) {
        return BMI2_E_INVALID_INPUT;
    }

    bmi270_ws63_intf_t *intf = (bmi270_ws63_intf_t *)intf_ptr;
    memset(reg_data, 0, len);

    i2c_data_t i2c_data = {
        .send_buf = &reg_addr,
        .send_len = 1,
        .receive_buf = reg_data,
        .receive_len = len,
    };

    errcode_t ret = uapi_i2c_master_writeread(intf->bus, intf->dev_addr, &i2c_data);
    if (ret == ERRCODE_SUCC) {
        return BMI2_INTF_RET_SUCCESS;
    }

    osal_printk("[BMI270_PORT] I2C read fail dev=0x%02X reg=0x%02X len=%lu ret=%d\r\n",
                intf->dev_addr, reg_addr, (unsigned long)len, (int)ret);
    return BMI2_E_COM_FAIL;
}

BMI2_INTF_RETURN_TYPE bmi270_ws63_i2c_write(uint8_t reg_addr,
                                            const uint8_t *reg_data, uint32_t len, void *intf_ptr)
{
    if (intf_ptr == NULL || (len > 0 && reg_data == NULL)) {
        return BMI2_E_INVALID_INPUT;
    }
    if (len > 256) {
        osal_printk("[BMI270_PORT] write len too large: %lu\r\n", (unsigned long)len);
        return BMI2_E_INVALID_INPUT;
    }

    bmi270_ws63_intf_t *intf = (bmi270_ws63_intf_t *)intf_ptr;

    g_port_write_buf[0] = reg_addr;
    if (len > 0) {
        memcpy(&g_port_write_buf[1], reg_data, len);
    }

    i2c_data_t i2c_data = {
        .send_buf = g_port_write_buf,
        .send_len = len + 1,
        .receive_buf = NULL,
        .receive_len = 0,
    };

    errcode_t ret = uapi_i2c_master_write(intf->bus, intf->dev_addr, &i2c_data);
    if (ret == ERRCODE_SUCC) {
        return BMI2_INTF_RET_SUCCESS;
    }

    osal_printk("[BMI270_PORT] I2C write fail dev=0x%02X reg=0x%02X len=%lu ret=%d\r\n",
                intf->dev_addr, reg_addr, (unsigned long)len, (int)ret);
    return BMI2_E_COM_FAIL;
}

void bmi270_ws63_delay_us(uint32_t period, void *intf_ptr)
{
    (void)intf_ptr;
    uapi_tcxo_delay_us(period);
}
