/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: BM-H63 board pin initialization for StarBridge WS63 master controller.
 */

#include "pinctrl.h"
#include "gpio.h"
#include "board_bmh63_pins.h"
#include "common_def.h"
#include "soc_osal.h"
#include "errcode.h"

void board_pins_init_safe_state(void)
{
    /* Spare GPIOs: high-Z input */
    uapi_pin_set_mode(PIN_USER_GPIO_02, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_GPIO_02, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_USER_GPIO_05, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_GPIO_05, GPIO_DIRECTION_INPUT);

    /* External SHT40 software-I2C lines (GPIO10/GPIO12): keep released (high-Z) */
    uapi_pin_set_mode(PIN_EXT_SHT40_SCL, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_EXT_SHT40_SCL, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_EXT_SHT40_SDA, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_EXT_SHT40_SDA, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_USER_UART2_RX, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_UART2_RX, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_USER_UART2_TX, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_UART2_TX, GPIO_DIRECTION_INPUT);

    /* Trigger outputs: default LOW, pull-up disabled */
    uapi_pin_set_mode(PIN_CAM_TRIG, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_CAM_TRIG, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_CAM_TRIG, GPIO_LEVEL_LOW);
    uapi_pin_set_pull(PIN_CAM_TRIG, PIN_PULL_TYPE_DISABLE);

    uapi_pin_set_mode(PIN_LIGHT_TRIG, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_LIGHT_TRIG, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_LIGHT_TRIG, GPIO_LEVEL_LOW);
    uapi_pin_set_pull(PIN_LIGHT_TRIG, PIN_PULL_TYPE_DISABLE);

    /* INA3221 alert pins: input with pull-up */
    uapi_pin_set_mode(PIN_INA_WARN, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_WARN, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_WARN, PIN_PULL_TYPE_UP);

    uapi_pin_set_mode(PIN_INA_CRIT, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_CRIT, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_CRIT, PIN_PULL_TYPE_UP);

    /* BMI270 INT1: input */
    uapi_pin_set_mode(PIN_BMI270_INT1, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_BMI270_INT1, GPIO_DIRECTION_INPUT);

    osal_printk("[BOARD] Pin safe state initialized.\r\n");
}

void board_i2c_inner_pinmux(void)
{
    uapi_pin_set_mode(PIN_I2C_INNER_SDA, PIN_MODE_I2C1_SDA);
    uapi_pin_set_mode(PIN_I2C_INNER_SCL, PIN_MODE_I2C1_SCL);
    osal_printk("[BOARD] Internal I2C pinmux done (I2C1).\r\n");
}

void board_trigger_pwm_pinmux(void)
{
    uapi_pin_set_mode(PIN_CAM_TRIG, PIN_MODE_PWM3);
    uapi_pin_set_mode(PIN_LIGHT_TRIG, PIN_MODE_PWM4);
    osal_printk("[BOARD] Trigger PWM pinmux done.\r\n");
}

void board_dbg_uart_pinmux(void)
{
    uapi_pin_set_mode(PIN_DBG_UART_TX, PIN_MODE_UART0_TXD);
    uapi_pin_set_mode(PIN_DBG_UART_RX, PIN_MODE_UART0_RXD);
    osal_printk("[BOARD] Debug UART0 pinmux done.\r\n");
}

void board_ss928_uart2_pinmux(void)
{
    uapi_pin_set_mode(PIN_SS928_UART_TX, PIN_MODE_UART2_TXD);
    uapi_pin_set_mode(PIN_SS928_UART_RX, PIN_MODE_UART2_RXD);

#if defined(CONFIG_PINCTRL_SUPPORT_IE)
    uapi_pin_set_ie(PIN_SS928_UART_RX, PIN_IE_1);
#endif

    osal_printk("[BOARD] SS928 UART2 pinmux done. TX=GPIO08 RX=GPIO07\r\n");
}
