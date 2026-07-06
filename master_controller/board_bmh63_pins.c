/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: BM-H63 board pin initialization for total_control.
 *              GNSS/PPS pins have been removed; former GNSS GPIOs are now spare.
 */

#include "pinctrl.h"
#include "gpio.h"
#include "board_bmh63_pins.h"
#include "common_def.h"
#include "soc_osal.h"
#include "errcode.h"

/**
 * @brief Initialize all pins to safe default state.
 *        Must be called FIRST before any other peripheral init.
 */
void board_pins_init_safe_state(void)
{
    /* GPIO02: external SHT40 software-I2C SDA. Keep released/high-Z at boot. */
    uapi_pin_set_mode(PIN_USER_GPIO_02, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_GPIO_02, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_USER_GPIO_05, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_GPIO_05, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_USER_UART2_RX, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_UART2_RX, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(PIN_USER_UART2_TX, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_USER_UART2_TX, GPIO_DIRECTION_INPUT);

    /* --- Trigger outputs: default LOW, NO pull-up (GPIO03/GPIO04) --- */
    uapi_pin_set_mode(PIN_CAM_TRIG, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_CAM_TRIG, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_CAM_TRIG, GPIO_LEVEL_LOW);
    uapi_pin_set_pull(PIN_CAM_TRIG, PIN_PULL_TYPE_DISABLE);  /* Must NOT pull-up */

    uapi_pin_set_mode(PIN_LIGHT_TRIG, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_LIGHT_TRIG, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_LIGHT_TRIG, GPIO_LEVEL_LOW);
    uapi_pin_set_pull(PIN_LIGHT_TRIG, PIN_PULL_TYPE_DISABLE);  /* Must NOT pull-up */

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

    osal_printk("[BOARD] Pin safe state initialized.\r\n");
}

/**
 * @brief Configure pinmux for internal I2C bus (I2C1).
 */
void board_i2c_inner_pinmux(void)
{
    uapi_pin_set_mode(PIN_I2C_INNER_SDA, PIN_MODE_I2C1_SDA);
    uapi_pin_set_mode(PIN_I2C_INNER_SCL, PIN_MODE_I2C1_SCL);
    osal_printk("[BOARD] Internal I2C pinmux done (I2C1).\r\n");
}

/**
 * @brief Configure pinmux for trigger PWM outputs.
 */
void board_trigger_pwm_pinmux(void)
{
    uapi_pin_set_mode(PIN_CAM_TRIG, PIN_MODE_PWM3);
    uapi_pin_set_mode(PIN_LIGHT_TRIG, PIN_MODE_PWM4);
    osal_printk("[BOARD] Trigger PWM pinmux done.\r\n");
}

/**
 * @brief Configure debug UART0 pinmux.
 */
void board_dbg_uart_pinmux(void)
{
    uapi_pin_set_mode(PIN_DBG_UART_TX, PIN_MODE_UART0_TXD);
    uapi_pin_set_mode(PIN_DBG_UART_RX, PIN_MODE_UART0_RXD);
    osal_printk("[BOARD] Debug UART0 pinmux done.\r\n");
}

/**
 * @brief Configure SS928 UART2 pinmux.
 *        TX=GPIO08 (UART2_TXD), RX=GPIO07 (UART2_RXD)
 */
void board_ss928_uart2_pinmux(void)
{
    uapi_pin_set_mode(PIN_SS928_UART_TX, PIN_MODE_UART2_TXD);
    uapi_pin_set_mode(PIN_SS928_UART_RX, PIN_MODE_UART2_RXD);

    /* Enable input buffer on RX pin */
#if defined(CONFIG_PINCTRL_SUPPORT_IE)
    uapi_pin_set_ie(PIN_SS928_UART_RX, PIN_IE_1);
#endif

    osal_printk("[BOARD] SS928 UART2 pinmux done. TX=GPIO08 RX=GPIO07\r\n");
}
