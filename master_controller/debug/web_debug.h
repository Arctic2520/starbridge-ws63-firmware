/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Web debug panel — HTML page and JSON APIs for hardware diagnostics.
 *              Provides I2C scan, INA3221 raw registers, BMI270/SHT40 debug info,
 *              fault decoding, and lightweight self-test without UART0.
 */

#ifndef WEB_DEBUG_H
#define WEB_DEBUG_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

uint32_t web_debug_build_page_html(char *buf, uint32_t buf_len);
uint32_t web_debug_build_debug_json(char *buf, uint32_t buf_len);
uint32_t web_debug_build_i2c_scan_json(char *buf, uint32_t buf_len);
uint32_t web_debug_build_ina_raw_json(char *buf, uint32_t buf_len);
uint32_t web_debug_build_bmi_debug_json(char *buf, uint32_t buf_len);
uint32_t web_debug_build_sht40_debug_json(char *buf, uint32_t buf_len);
uint32_t web_debug_build_faults_json(char *buf, uint32_t buf_len);

bool web_debug_run_selftest(char *rsp_buf, uint32_t rsp_len);

#ifdef __cplusplus
}
#endif

#endif /* WEB_DEBUG_H */
