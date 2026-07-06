/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Board self-test module for total_control.
 *              Performs hardware verification at boot:
 *                - GPIO safe state check
 *                - Internal I2C bus scan
 *                - INA3221 test (MFG/DIE ID, voltage readings)
 *                - SHT40 test (internal + external)
 *                - BMI270 chip ID probe
 *                - Trigger output test pulse
 *              No GNSS/PPS tests — GNSS subsystem has been removed.
 */

#ifndef BOARD_SELF_TEST_H
#define BOARD_SELF_TEST_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Self-Test Configuration
 * ============================================================================ */
#ifndef CONFIG_BOARD_SELF_TEST_ENABLE
#define CONFIG_BOARD_SELF_TEST_ENABLE  1
#endif

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Run the complete board self-test sequence.
 *        Prints results to debug UART.
 *        Non-blocking for non-critical failures - sets fault flags
 *        but does not halt the system.
 */
void board_self_test(void);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* BOARD_SELF_TEST_H */
