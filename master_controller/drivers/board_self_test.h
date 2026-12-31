/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Board self-test module header for StarBridge WS63 master controller.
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
