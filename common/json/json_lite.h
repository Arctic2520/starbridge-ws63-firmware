/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Lightweight, zero-allocation JSON field extraction and
 *              fixed-point formatting helpers for embedded C.
 */

#ifndef JSON_LITE_H
#define JSON_LITE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Extract a signed 32-bit integer value for an exact JSON object key.
 *        Safely skips keys appearing inside JSON string values and clamps/rejects overflow.
 */
bool json_lite_get_int(const char *json, const char *key, int32_t *out_val);

/**
 * @brief Extract an unsigned 32-bit integer value for an exact JSON object key.
 */
bool json_lite_get_uint32(const char *json, const char *key, uint32_t *out_val);

/**
 * @brief Extract a UTF-8 string value for an exact JSON object key, unescaping
 *        standard sequences (\", \\, \n, \r, \t). Always null-terminates out_buf.
 */
bool json_lite_get_string(const char *json, const char *key, char *out_buf, size_t max_len);

/**
 * @brief Locate the opening '{' of a nested JSON object value for an exact key.
 * @return Pointer to '{', or NULL if not found.
 */
const char *json_lite_find_object(const char *json, const char *key);

/**
 * @brief Locate the opening '[' of a nested JSON array value for an exact key.
 * @return Pointer to '[', or NULL if not found.
 */
const char *json_lite_find_array(const char *json, const char *key);

/**
 * @brief Format scaled integer values without relying on printf("%f") stack usage.
 */
void json_lite_format_fixed_1(char *buf, size_t len, int32_t value_x10);
void json_lite_format_fixed_2(char *buf, size_t len, int32_t value_x100);
void json_lite_format_fixed_3(char *buf, size_t len, int32_t value_x1000);

#ifdef __cplusplus
}
#endif

#endif /* JSON_LITE_H */
