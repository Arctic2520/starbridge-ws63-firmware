/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi main controller for total_control.
 *              Initializes WiFi SoftAP mode using wifi_hotspot API.
 *              (WiFi data/command server tasks removed — unified in wifi_http_server.)
 */

#ifndef WIFI_MAIN_CONTROLLER_H
#define WIFI_MAIN_CONTROLLER_H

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
 * @brief Initialize the WiFi main controller in SoftAP mode.
 *        Uses wifi_hotspot API (same as PWM/motor_wifi_softap.c).
 *        SSID: TotalControl, Password: 12345678, IP: 192.168.43.1
 * @return true on success.
 */
bool wifi_main_controller_init(void);

/**
 * @brief Check if WiFi SoftAP is ready.
 * @return true if WiFi SoftAP is active.
 */
bool wifi_is_ready(void);

/**
 * @brief Get WiFi SoftAP IP address string.
 * @return IP address string ("192.168.43.1").
 */
const char *wifi_get_ap_ip_str(void);

/*
 * NOTE: wifi_data_server_task() and wifi_command_server_task() are DELETED.
 *       Do NOT create these tasks. All HTTP routing is handled by
 *       wifi_http_server_task() in wifi/wifi_http_server.c.
 *       wifi_data_server.c is used only as HTML/JSON builder.
 *       wifi_command_server.c is used only as command parser/handler.
 */

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* WIFI_MAIN_CONTROLLER_H */
