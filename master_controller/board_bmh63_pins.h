/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: BM-H63 pin definitions for StarBridge WS63 master controller.
 *              Verified against schematic SCH_发射端+主控端_2026-06-25.pdf.
 */

#ifndef BOARD_BMH63_PINS_H
#define BOARD_BMH63_PINS_H

#include "platform_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Board Capability & Shunt Defaults
 * ============================================================================ */
#define BOARD_HAS_EXTERNAL_SHT40             1
#define BOARD_DEFAULT_INA3221_CH1_SHUNT_MOHM 20

#ifndef CONFIG_SHT40_EXTERNAL_SCL_GPIO
#define CONFIG_SHT40_EXTERNAL_SCL_GPIO       10
#endif
#ifndef CONFIG_SHT40_EXTERNAL_SDA_GPIO
#define CONFIG_SHT40_EXTERNAL_SDA_GPIO       12
#endif

/* ============================================================================
 * Pin Assignments
 * ============================================================================ */

/* Spare User GPIOs */
#define PIN_USER_GPIO_02       GPIO_02   /* Pin11, spare GPIO */
#define PIN_USER_GPIO_05       GPIO_05   /* Pin7,  spare GPIO */
#define PIN_USER_UART2_RX      GPIO_07   /* Pin20, UART2_RXD */
#define PIN_USER_UART2_TX      GPIO_08   /* Pin19, UART2_TXD */

/* SS928 UART2 — formal link to edge gateway */
#define PIN_SS928_UART_RX      GPIO_07   /* Pin20, UART2_RXD, from SS928_TX */
#define PIN_SS928_UART_TX      GPIO_08   /* Pin19, UART2_TXD, to SS928_RX */
#define UART_BUS_SS928         2

/* Internal I2C Bus (I2C1) */
#define PIN_I2C_INNER_SDA      GPIO_15   /* Pin26, I2C1_SDA */
#define PIN_I2C_INNER_SCL      GPIO_16   /* Pin27, I2C1_SCL */

/* INA3221 Alert Pins (per SCH_发射端+主控端_2026-06-25.pdf: Pin31=CRIT, Pin32=WARN) */
#define PIN_INA_CRIT           GPIO_13   /* Pin31, WS63_GPIO_INA_CRIT input */
#define PIN_INA_WARN           GPIO_14   /* Pin32, WS63_GPIO_INA_WARN input */

/* BMI270 */
#define PIN_BMI270_INT1        GPIO_00   /* Pin2,  BMI270 interrupt 1 */

/* External SHT40 Software I2C (CN1: Pin10=GPIO10 SCL, Pin24=GPIO12 SDA) */
#define PIN_EXT_SHT40_SCL      ((pin_t)CONFIG_SHT40_EXTERNAL_SCL_GPIO)
#define PIN_EXT_SHT40_SDA      ((pin_t)CONFIG_SHT40_EXTERNAL_SDA_GPIO)

/* Local Debug Trigger Outputs */
#define PIN_CAM_TRIG           GPIO_03   /* Pin5,  camera trigger (PWM3) */
#define PIN_LIGHT_TRIG         GPIO_04   /* Pin6,  IR light trigger (PWM4) */

/* Debug UART (UART0) */
#define PIN_DBG_UART_TX        GPIO_17   /* Pin21, UART0_TXD */
#define PIN_DBG_UART_RX        GPIO_18   /* Pin22, UART0_RXD */

/* ============================================================================
 * Bus / Peripheral IDs & Pinmux Modes
 * ============================================================================ */
#define UART_BUS_DBG           0
#define I2C_BUS_INNER          1
#define PWM_CHANNEL_CAM        3
#define PWM_CHANNEL_LIGHT      4
#define PWM_GROUP_ID           0

#define PIN_MODE_UART2_RXD     PIN_MODE_2
#define PIN_MODE_UART2_TXD     PIN_MODE_2
#define PIN_MODE_I2C1_SDA      PIN_MODE_2
#define PIN_MODE_I2C1_SCL      PIN_MODE_2
#define PIN_MODE_PWM3          PIN_MODE_1
#define PIN_MODE_PWM4          PIN_MODE_1
#define PIN_MODE_UART0_TXD     PIN_MODE_1
#define PIN_MODE_UART0_RXD     PIN_MODE_1

/* ============================================================================
 * I2C Device Addresses & GPIO Interrupt Triggers
 * ============================================================================ */
#define INA3221_ADDR           0x40
#define SHT40_ADDR             0x44
#define BMI270_ADDR            0x68

#define GPIO_TRIG_RISING       1
#define GPIO_TRIG_FALLING      2
#define GPIO_TRIG_BOTH         3
#define GPIO_TRIG_LOW          4
#define GPIO_TRIG_HIGH         8

void board_pins_init_safe_state(void);
void board_i2c_inner_pinmux(void);
void board_trigger_pwm_pinmux(void);
void board_dbg_uart_pinmux(void);
void board_ss928_uart2_pinmux(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_BMH63_PINS_H */
