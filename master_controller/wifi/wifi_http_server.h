/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi HTTP server for total_control.
 *              Single unified HTTP server task handling all routes:
 *                GET  /              → HTML page
 *                GET  /api/status    → JSON status
 *                GET  /api/ping      → health check
 *                POST /api/trigger   → send light command
 *                POST /api/light/off → turn light off
 */

#ifndef WIFI_HTTP_SERVER_H
#define WIFI_HTTP_SERVER_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * Data Structures
 * ============================================================================ */

typedef struct {
    char method[8];
    char path[64];
    char body[512];
    uint32_t content_length;
} http_request_t;

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief The WiFi HTTP server task.
 *        Listens on CONFIG_WIFI_HTTP_SERVER_PORT, parses HTTP requests,
 *        and routes to appropriate handlers.
 */
void *wifi_http_server_task(const char *arg);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* WIFI_HTTP_SERVER_H */
