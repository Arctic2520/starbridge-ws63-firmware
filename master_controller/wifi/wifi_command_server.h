/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi command server - receives user trigger commands.
 *              Parses JSON commands and dispatches to control_command module.
 */

#ifndef WIFI_COMMAND_SERVER_H
#define WIFI_COMMAND_SERVER_H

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
 * @brief Process an incoming JSON trigger command string.
 *        Parses, validates, and dispatches to control_command handler.
 * @param json_str   JSON command string.
 * @param rsp_buf    Response buffer (may be NULL).
 * @param rsp_len    Response buffer size.
 * @return true if command was handled successfully.
 */
bool wifi_command_process_json(const char *json_str, char *rsp_buf, uint32_t rsp_len);

/**
 * @brief Process a raw command string (simple format: "key=value key=value ...").
 *        Backward compatible alternative to JSON format.
 * @param cmd_str    Command string.
 * @param rsp_buf    Response buffer (may be NULL).
 * @param rsp_len    Response buffer size.
 * @return true if command was handled successfully.
 */
bool wifi_command_process_raw(const char *cmd_str, char *rsp_buf, uint32_t rsp_len);

/**
 * @brief Process an off command (JSON or empty body).
 *        Sends REMOTE_LIGHT_MODE_OFF to the specified target node.
 * @param json_str  JSON string with optional target_node_id (may be NULL).
 * @param rsp_buf   Response buffer.
 * @param rsp_len   Response buffer size.
 * @return true if command was sent successfully.
 */
bool wifi_command_process_off(const char *json_str, char *rsp_buf, uint32_t rsp_len);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* WIFI_COMMAND_SERVER_H */
