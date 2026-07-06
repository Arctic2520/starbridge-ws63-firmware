/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: BM-H63 pin definitions for total_control main controller.
 *              GNSS pins have been removed; former GNSS GPIOs are now reserved
 *              as spare user GPIOs.
 */

#ifndef BOARD_BMH63_PINS_H
#define BOARD_BMH63_PINS_H

#include "platform_core.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Pin Assignments
 * ============================================================================ */

/* Spare User GPIOs (formerly GNSS ATGM332D) */
#define PIN_USER_GPIO_02       GPIO_02   /* Pin11, external SHT40 software I2C SDA */
#define PIN_USER_GPIO_05       GPIO_05   /* Pin7,  formerly GNSS_PWR_EN_N, now spare */
#define PIN_USER_UART2_RX      GPIO_07   /* Pin20, UART2_RXD, spare */
#define PIN_USER_UART2_TX      GPIO_08   /* Pin19, UART2_TXD, spare */

/* SS928 UART2 — formal link to edge gateway */
#define PIN_SS928_UART_RX      GPIO_07   /* Pin20, UART2_RXD, from SS928_TX */
#define PIN_SS928_UART_TX      GPIO_08   /* Pin19, UART2_TXD, to SS928_RX */
#define UART_BUS_SS928         2

/* Internal I2C Bus (I2C1) */
#define PIN_I2C_INNER_SDA      GPIO_15   /* Pin26, I2C1_SDA */
#define PIN_I2C_INNER_SCL      GPIO_16   /* Pin27, I2C1_SCL */

/* INA3221 Alert Pins */
#define PIN_INA_WARN           GPIO_13   /* Pin31, INA WARNING input */
#define PIN_INA_CRIT           GPIO_14   /* Pin32, INA CRITICAL input */

/* BMI270 */
#define PIN_BMI270_INT1        GPIO_00   /* Pin2,  BMI270 interrupt 1 */

/* External SHT40 Software I2C */
#define PIN_EXT_SHT40_SCL      GPIO_10   /* Pin10, software I2C SCL */
#define PIN_EXT_SHT40_SDA      GPIO_12   /* Pin25, software I2C SDA */

/* Trigger Outputs */
#define PIN_CAM_TRIG           GPIO_03   /* Pin5,  camera trigger (PWM3) */
#define PIN_LIGHT_TRIG         GPIO_04   /* Pin6,  IR light trigger (PWM4) */

/* Debug UART (UART0) - reserved for logging/flashing */
#define PIN_DBG_UART_TX        GPIO_17   /* Pin21, UART0_TXD */
#define PIN_DBG_UART_RX        GPIO_18   /* Pin22, UART0_RXD */

/* ============================================================================
 * Bus / Peripheral IDs
 * ============================================================================ */

/* UART Bus IDs */
#define UART_BUS_DBG           0         /* UART0 - debug/log */

/* I2C Bus IDs */
#define I2C_BUS_INNER          1         /* I2C1 - internal bus (INA3221, SHT40, BMI270) */

/* PWM Channels */
#define PWM_CHANNEL_CAM        3         /* PWM3 - Camera trigger */
#define PWM_CHANNEL_LIGHT      4         /* PWM4 - IR light trigger */

/* PWM Group (V151) */
#define PWM_GROUP_ID           0

/* ============================================================================
 * Pinmux Mode Values
 *
 * These are the alternate function mode numbers for each pin.
 * Mode 0 = GPIO function (PIN_MODE_0 = HAL_PIO_FUNC_GPIO).
 * Other modes select specific peripheral functions.
 *
 * Based on BM-H63 pinout table:
 *   GPIO03 / Pin5:  mode 1 = PWM3
 *   GPIO04 / Pin6:  mode 1 = PWM4
 *   GPIO17 / Pin21: mode 1 = UART0_TXD
 *   GPIO18 / Pin22: mode 1 = UART0_RXD
 *   GPIO15 / Pin26: mode 2 = I2C1_SDA
 *   GPIO16 / Pin27: mode 2 = I2C1_SCL
 * ============================================================================ */

/* Former GNSS UART2 pinmux modes - kept as reference, not used in main flow */
#define PIN_MODE_UART2_RXD     PIN_MODE_2   /* GPIO07 mode 2 = UART2_RXD */
#define PIN_MODE_UART2_TXD     PIN_MODE_2   /* GPIO08 mode 2 = UART2_TXD */

/* I2C1 pinmux modes */
#define PIN_MODE_I2C1_SDA      PIN_MODE_2   /* GPIO15 mode 2 = I2C1_SDA */
#define PIN_MODE_I2C1_SCL      PIN_MODE_2   /* GPIO16 mode 2 = I2C1_SCL */

/* PWM pinmux modes */
#define PIN_MODE_PWM3          PIN_MODE_1   /* GPIO03 mode 1 = PWM3 */
#define PIN_MODE_PWM4          PIN_MODE_1   /* GPIO04 mode 1 = PWM4 */

/* Debug UART0 pinmux modes */
#define PIN_MODE_UART0_TXD     PIN_MODE_1   /* GPIO17 mode 1 = UART0_TXD */
#define PIN_MODE_UART0_RXD     PIN_MODE_1   /* GPIO18 mode 1 = UART0_RXD */

/* ============================================================================
 * I2C Device Addresses
 * ============================================================================ */
#define INA3221_ADDR            0x40     /* A0 = GND */
#define SHT40_ADDR              0x44     /* Fixed address */
#define BMI270_ADDR             0x68     /* SDO = GND */

/* ============================================================================
 * GPIO Interrupt Trigger Types
 * ============================================================================ */
#define GPIO_TRIG_RISING        1
#define GPIO_TRIG_FALLING       2
#define GPIO_TRIG_BOTH          3
#define GPIO_TRIG_LOW           4
#define GPIO_TRIG_HIGH          8

/* ============================================================================
 * Board Initialization Functions
 * ============================================================================ */

/**
 * @brief Initialize all pins to safe default state. Must be called FIRST.
 */
void board_pins_init_safe_state(void);

/**
 * @brief Configure pinmux for internal I2C bus (I2C1).
 */
void board_i2c_inner_pinmux(void);

/**
 * @brief Configure pinmux for trigger PWM outputs.
 */
void board_trigger_pwm_pinmux(void);

/**
 * @brief Configure debug UART0 pinmux.
 */
void board_dbg_uart_pinmux(void);

/**
 * @brief Configure SS928 UART2 pinmux.
 */
void board_ss928_uart2_pinmux(void);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* BOARD_BMH63_PINS_H */
