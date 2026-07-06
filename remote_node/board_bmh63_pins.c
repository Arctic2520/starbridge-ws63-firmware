/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: BM-H63 board pin initialization for peripheral_LED.
 *              GPIO12 output LOW (LED off by default).
 *              GPIO05 output LOW (allow charge by default).
 */

#include "pinctrl.h"
#include "gpio.h"
#include "board_bmh63_pins.h"
#include "common_def.h"
#include "soc_osal.h"
#include "errcode.h"

void board_pins_init_safe_state(void)
{
    /* --- LED control: GPIO12 output LOW (LED OFF by default) --- */
    uapi_pin_set_mode(PIN_LED_PDIM, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_LED_PDIM, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_LED_PDIM, GPIO_LEVEL_LOW);

    /* --- Charger disable: GPIO05 output LOW (allow charge) --- */
    uapi_pin_set_mode(PIN_CHG_DIS, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_CHG_DIS, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_CHG_DIS, GPIO_LEVEL_LOW);

    /* --- Charger status: GPIO10/GPIO02 input --- */
    uapi_pin_set_mode(PIN_CHG_STAT1, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_CHG_STAT1, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_CHG_STAT2, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_CHG_STAT2, GPIO_DIRECTION_INPUT);

    /* --- INA alert pins: input with pull-up --- */
    uapi_pin_set_mode(PIN_INA_WARN, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_WARN, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_WARN, PIN_PULL_TYPE_UP);

    uapi_pin_set_mode(PIN_INA_CRIT, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_INA_CRIT, GPIO_DIRECTION_INPUT);
    uapi_pin_set_pull(PIN_INA_CRIT, PIN_PULL_TYPE_UP);

    /* --- BMI270 INT1: input --- */
    uapi_pin_set_mode(PIN_BMI270_INT1, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_BMI270_INT1, GPIO_DIRECTION_INPUT);

    osal_printk("[BOARD] Pin safe state: LED=OFF, CHG=ALLOW.\r\n");
}

void board_dbg_uart_pinmux(void)
{
    uapi_pin_set_mode(PIN_DBG_UART_TX, PIN_MODE_UART0_TXD);
    uapi_pin_set_mode(PIN_DBG_UART_RX, PIN_MODE_UART0_RXD);
    osal_printk("[BOARD] Debug UART0 pinmux done.\r\n");
}

void board_i2c_inner_pinmux(void)
{
    uapi_pin_set_mode(PIN_I2C_INNER_SDA, PIN_MODE_I2C1_SDA);
    uapi_pin_set_mode(PIN_I2C_INNER_SCL, PIN_MODE_I2C1_SCL);
    osal_printk("[BOARD] Internal I2C1 pinmux done.\r\n");
}
