/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: BM-H63 pin definitions for peripheral_LED receiver node.
 *              IR LED control via GPIO12, sensors via I2C1, charger monitoring.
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
 * Node Identity
 * ============================================================================ */
#ifndef CONFIG_PERIPHERAL_NODE_ID
#define CONFIG_PERIPHERAL_NODE_ID  1
#endif
#define NODE_ID_DEFAULT            CONFIG_PERIPHERAL_NODE_ID

/* ============================================================================
 * Pin Assignments
 * ============================================================================ */

/* LED Control */
#define PIN_LED_PDIM              GPIO_12   /* Pin25, TPS92512 PDIM, IR LED control */

/* Charger Control & Status (BQ24650) */
#define PIN_CHG_DIS               GPIO_05   /* Pin7,  CHG_DIS, output low = allow charge */
#define PIN_CHG_STAT1             GPIO_10   /* Pin10, BQ24650 STAT1 input */
#define PIN_CHG_STAT2             GPIO_02   /* Pin11, BQ24650 STAT2 input */

/* Internal I2C Bus (I2C1) */
#define PIN_I2C_INNER_SDA         GPIO_15   /* Pin26, I2C1_SDA */
#define PIN_I2C_INNER_SCL         GPIO_16   /* Pin27, I2C1_SCL */

/* INA3221 Alert Pins */
#define PIN_INA_WARN              GPIO_13   /* Pin31, INA WARNING input */
#define PIN_INA_CRIT              GPIO_14   /* Pin32, INA CRITICAL input */

/* BMI270 */
#define PIN_BMI270_INT1           GPIO_00   /* Pin2,  BMI270 interrupt 1 */

/* Debug UART (UART0) */
#define PIN_DBG_UART_TX           GPIO_17   /* Pin21, UART0_TXD */
#define PIN_DBG_UART_RX           GPIO_18   /* Pin22, UART0_RXD */

/* ============================================================================
 * Bus / Peripheral IDs
 * ============================================================================ */

#define UART_BUS_DBG              0         /* UART0 - debug/log */
#define I2C_BUS_INNER             1         /* I2C1 - internal bus */

/* ============================================================================
 * I2C Device Addresses
 * ============================================================================ */
#define INA3221_ADDR               0x40     /* A0 = GND */
#define SHT40_ADDR                 0x44     /* Fixed address */
#define BMI270_ADDR                0x69     /* Receiver board measured: SDO/SA0 effective HIGH; driver keeps 0x68 fallback */

/* ============================================================================
 * Pinmux Mode Values
 * ============================================================================ */
#define PIN_MODE_I2C1_SDA         PIN_MODE_2   /* GPIO15 mode 2 = I2C1_SDA */
#define PIN_MODE_I2C1_SCL         PIN_MODE_2   /* GPIO16 mode 2 = I2C1_SCL */
#define PIN_MODE_UART0_TXD        PIN_MODE_1   /* GPIO17 mode 1 = UART0_TXD */
#define PIN_MODE_UART0_RXD        PIN_MODE_1   /* GPIO18 mode 1 = UART0_RXD */

/* ============================================================================
 * Charger State Constants
 * ============================================================================ */
#define CHARGER_STATE_UNKNOWN      0
#define CHARGER_STATE_CHARGING     1
#define CHARGER_STATE_FULL         2
#define CHARGER_STATE_FAULT        3
#define CHARGER_STATE_STANDBY      4

/* ============================================================================
 * Board Initialization Functions
 * ============================================================================ */

void board_pins_init_safe_state(void);
void board_dbg_uart_pinmux(void);
void board_i2c_inner_pinmux(void);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* BOARD_BMH63_PINS_H */
