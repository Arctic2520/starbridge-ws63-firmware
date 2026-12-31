/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Lightweight, zero-allocation JSON field extraction and
 *              fixed-point formatting helpers for embedded C.
 */

#include "json_lite.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>

static const char *skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
        p++;
    }
    return p;
}

/* Advance past a quoted string starting after the opening '"'.
 * Returns pointer to the character immediately after closing '"', or '\0'. */
static const char *skip_quoted_string(const char *p)
{
    while (*p != '\0') {
        if (*p == '\\') {
            p++;
            if (*p != '\0') {
                p++;
            }
            continue;
        }
        if (*p == '"') {
            return p + 1;
        }
        p++;
    }
    return p;
}

/* Find the value start right after `"key" :` outside string values. */
static const char *find_key_value(const char *json, const char *key)
{
    if (json == NULL || key == NULL || key[0] == '\0') {
        return NULL;
    }

    size_t key_len = strlen(key);
    const char *p = json;

    while (*p != '\0') {
        p = skip_ws(p);
        if (*p == '"') {
            const char *str_start = p + 1;
            const char *after_quote = skip_quoted_string(str_start);
            size_t tok_len = (after_quote > str_start && *(after_quote - 1) == '"')
                             ? (size_t)((after_quote - 1) - str_start)
                             : 0;

            const char *after_ws = skip_ws(after_quote);
            if (*after_ws == ':') {
                /* This quoted token is an object key */
                if (tok_len == key_len && memcmp(str_start, key, key_len) == 0) {
                    return skip_ws(after_ws + 1);
                }
                p = after_ws + 1;
                continue;
            }
            p = after_quote;
            continue;
        }
        p++;
    }

    return NULL;
}

bool json_lite_get_int(const char *json, const char *key, int32_t *out_val)
{
    if (out_val == NULL) {
        return false;
    }

    const char *p = find_key_value(json, key);
    if (p == NULL) {
        return false;
    }

    bool negative = false;
    if (*p == '-') {
        negative = true;
        p++;
    } else if (*p == '+') {
        p++;
    }

    if (*p < '0' || *p > '9') {
        return false;
    }

    int64_t acc = 0;
    while (*p >= '0' && *p <= '9') {
        acc = acc * 10 + (*p - '0');
        if (!negative && acc > INT32_MAX) {
            return false;
        }
        if (negative && -acc < INT32_MIN) {
            return false;
        }
        p++;
    }

    *out_val = (int32_t)(negative ? -acc : acc);
    return true;
}

bool json_lite_get_uint32(const char *json, const char *key, uint32_t *out_val)
{
    if (out_val == NULL) {
        return false;
    }

    const char *p = find_key_value(json, key);
    if (p == NULL || *p < '0' || *p > '9') {
        return false;
    }

    uint64_t acc = 0;
    while (*p >= '0' && *p <= '9') {
        acc = acc * 10ULL + (uint64_t)(*p - '0');
        if (acc > UINT32_MAX) {
            return false;
        }
        p++;
    }

    *out_val = (uint32_t)acc;
    return true;
}

bool json_lite_get_string(const char *json, const char *key, char *out_buf, size_t max_len)
{
    if (out_buf == NULL || max_len == 0) {
        return false;
    }
    out_buf[0] = '\0';

    const char *p = find_key_value(json, key);
    if (p == NULL || *p != '"') {
        return false;
    }
    p++; /* skip opening quote */

    size_t i = 0;
    while (*p != '\0' && *p != '"') {
        char c = *p++;
        if (c == '\\') {
            if (*p == '\0') {
                break;
            }
            char esc = *p++;
            switch (esc) {
            case '"':  c = '"';  break;
            case '\\': c = '\\'; break;
            case '/':  c = '/';  break;
            case 'n':  c = '\n'; break;
            case 'r':  c = '\r'; break;
            case 't':  c = '\t'; break;
            default:   c = esc;  break;
            }
        }
        if (i + 1 < max_len) {
            out_buf[i++] = c;
        }
    }

    out_buf[i] = '\0';
    return (*p == '"');
}

const char *json_lite_find_object(const char *json, const char *key)
{
    const char *p = find_key_value(json, key);
    if (p != NULL && *p == '{') {
        return p;
    }
    return NULL;
}

const char *json_lite_find_array(const char *json, const char *key)
{
    const char *p = find_key_value(json, key);
    if (p != NULL && *p == '[') {
        return p;
    }
    return NULL;
}

void json_lite_format_fixed_1(char *buf, size_t len, int32_t value_x10)
{
    if (buf == NULL || len == 0) return;
    bool neg = (value_x10 < 0);
    int64_t mag = neg ? -(int64_t)value_x10 : (int64_t)value_x10;
    long whole = (long)(mag / 10);
    long frac = (long)(mag % 10);
    snprintf(buf, len, "%s%ld.%01ld", neg ? "-" : "", whole, frac);
}

void json_lite_format_fixed_2(char *buf, size_t len, int32_t value_x100)
{
    if (buf == NULL || len == 0) return;
    bool neg = (value_x100 < 0);
    int64_t mag = neg ? -(int64_t)value_x100 : (int64_t)value_x100;
    long whole = (long)(mag / 100);
    long frac = (long)(mag % 100);
    snprintf(buf, len, "%s%ld.%02ld", neg ? "-" : "", whole, frac);
}

void json_lite_format_fixed_3(char *buf, size_t len, int32_t value_x1000)
{
    if (buf == NULL || len == 0) return;
    bool neg = (value_x1000 < 0);
    int64_t mag = neg ? -(int64_t)value_x1000 : (int64_t)value_x1000;
    long whole = (long)(mag / 1000);
    long frac = (long)(mag % 1000);
    snprintf(buf, len, "%s%ld.%03ld", neg ? "-" : "", whole, frac);
}
