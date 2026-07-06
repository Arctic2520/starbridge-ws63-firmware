/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi data server - provides sensor status data to connected clients.
 *              Supports simple TCP server and JSON status output.
 */

#ifndef WIFI_DATA_SERVER_H
#define WIFI_DATA_SERVER_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Get pointer to the static index HTML page (no copy).
 * @return Pointer to null-terminated static HTML string.
 */
const char *wifi_data_get_index_html(void);

/**
 * @brief Get length of the static index HTML page.
 * @return Length in bytes (excluding null terminator).
 */
uint32_t wifi_data_get_index_html_len(void);

/**
 * @brief Build the main HTML page for the web interface (deprecated: use get_index_html).
 *        Copies HTML to provided buffer. Use get_index_html for direct access.
 *        Returns an embedded HTML page with JavaScript for live data refresh
 *        and light control.
 * @param buf     Output buffer.
 * @param buf_len Buffer length.
 * @return Number of bytes written (excluding null terminator).
 */
uint32_t wifi_data_build_index_html(char *buf, uint32_t buf_len);

/**
 * @brief Build a JSON status string from current system status.
 *        Caller provides buffer.
 * @param buf    Output buffer.
 * @param buf_len Buffer length.
 * @param seq    Status sequence number.
 * @return Number of bytes written (excluding null terminator).
 */
uint32_t wifi_data_build_status_json(char *buf, uint32_t buf_len, uint32_t seq);

/**
 * @brief Build a JSON command response.
 * @param buf       Output buffer.
 * @param buf_len   Buffer length.
 * @param ok        Whether command succeeded.
 * @param cmd_seq   Command sequence number.
 * @param message   Optional message string.
 * @param error     Optional error string.
 * @return Number of bytes written.
 */
uint32_t wifi_data_build_response_json(char *buf, uint32_t buf_len,
                                       bool ok, uint32_t cmd_seq,
                                       const char *message, const char *error);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* WIFI_DATA_SERVER_H */
