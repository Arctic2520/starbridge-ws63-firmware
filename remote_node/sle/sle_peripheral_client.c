/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE peripheral client — complete implementation.
 *              1. Register SSAP client + notify callback.
 *              2. Seek/scan for TOTAL_CTRL server.
 *              3. Connect on discovery, discover service/property, enable notify.
 *              4. Receive LED_SEQ_CMD → dispatch to led_controller → send ACK via ssapc_write_req.
 *              5. Periodically send remote_node_status_packet_t via ssapc_write_req.
 *              6. Auto re-seek on disconnect.
 *
 * NOTE: API names (sle_connect_remote_device, ssapc_find_structure, etc.)
 *       should match your WS63 SDK version. Adjust if SDK differs.
 */

#include <string.h>
#include <stdio.h>
#include "soc_osal.h"
#include "gpio.h"
#include "tcxo.h"
#include "sle_common.h"
#include "sle_errcode.h"
#include "sle_ssap_client.h"
#include "sle_ssap_stru.h"
#include "sle_connection_manager.h"
#include "sle_device_discovery.h"
#include "board_bmh63_pins.h"
#include "sensor_manager.h"
#include "ina3221.h"
#include "sht40.h"
#include "bmi270_port.h"
#include "../led/led_controller.h"
#include "sle_peripheral_client.h"
#include "sle_packet.h"

#ifndef CONFIG_LED_SAFE_OFF_ON_SLE_DISCONNECT
#define CONFIG_LED_SAFE_OFF_ON_SLE_DISCONNECT 1
#endif

/* ============================================================================
 * Configuration
 * ============================================================================ */
#ifndef CONFIG_REMOTE_STATUS_PERIOD_MS
#define CONFIG_REMOTE_STATUS_PERIOD_MS  5000
#endif
#ifndef CONFIG_SLE_RECONNECT_DELAY_MS
#define CONFIG_SLE_RECONNECT_DELAY_MS   3000
#endif
#ifndef CONFIG_SLE_SEEK_INTERVAL
#define CONFIG_SLE_SEEK_INTERVAL        100
#endif
#ifndef CONFIG_SLE_SEEK_WINDOW
#define CONFIG_SLE_SEEK_WINDOW          100
#endif

/* TOTAL_CTRL service UUID — must match sle_main_controller.c */
#define TOTAL_CTRL_SERVICE_UUID_16  0x060B
static const sle_uuid_t g_app_uuid = {
    .len = 16,
    .uuid = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80,
             0x00, 0x10, 0x00, 0x00, 0x0B, 0x06, 0x00, 0x00}
};

#define TOTAL_CTRL_NAME                                    "TOTAL_CTRL"
#define TOTAL_CTRL_NAME_LEN                                10

/* SLE AD Type constants (matching sle_speed_server_adv.h in SDK) */
#define SLE_ADV_TYPE_DISCOVERY_LEVEL                       0x01
#define SLE_ADV_TYPE_COMPLETE_LIST_OF_16BIT_SERVICE_UUIDS  0x05
#define SLE_ADV_TYPE_COMPLETE_LOCAL_NAME                   0x0B
#define SLE_ADV_TYPE_TX_POWER_LEVEL                        0x0C
#define SLE_ADV_TYPE_SLB_COMMUNICATION_DOMAIN              0x0D


/* ============================================================================
 * Static State
 * ============================================================================ */
static bool g_initialized = false;
static bool g_stack_enabled = false;
static bool g_connected = false;
static bool g_service_ready = false;         /* service discovered, notify enabled */
static uint16_t g_server_conn_id = 0xFFFF;
static uint8_t g_ssap_client_id = 0;
static uint16_t g_property_handle = 0;
static uint16_t g_service_start_handle = 0;
static uint32_t g_status_seq = 0;
/* Last RSSI returned asynchronously by the SLE controller. 0 dBm is not a
 * useful "unknown" value because it looks like an impossibly strong link. */
static volatile int8_t g_latest_rssi = -127;
static bool g_seeking = false;
static bool g_connecting = false;
static bool g_connect_pending = false;

static sle_addr_t g_remote_addr = {0};
static const uint8_t g_target_addr[SLE_ADDR_LEN] = {
    0x11, 0x22, 0x33, 0x44, 0x55, 0x67
};
static sle_addr_t g_local_addr = {
    .type = 0,
    .addr = {0x11, 0x22, 0x33, 0x44, 0x55, 0x68}
};

/* ============================================================================
 * Forward Declarations
 * ============================================================================ */
static void sle_start_seeking(void);

/* ============================================================================
 * SSAP Client Callbacks
 * ============================================================================ */

static void ssapc_find_structure_cb(uint8_t client_id, uint16_t conn_id,
                                    ssapc_find_service_result_t *service,
                                    errcode_t status)
{
    unused(client_id);
    unused(conn_id);
    if (status != ERRCODE_SUCC || service == NULL) return;

    /* Per SDK pattern: accept the first primary service without UUID filtering.
     * UUID comparison across 16/128-bit representations is fragile. */
    if (g_service_start_handle == 0) {
        g_service_start_handle = service->start_hdl;
        osal_printk("[SLE_CLIENT] Service: start=0x%x end=0x%x\r\n",
                    service->start_hdl, service->end_hdl);
    }
}

static void ssapc_find_property_cb(uint8_t client_id, uint16_t conn_id,
                                   ssapc_find_property_result_t *property,
                                   errcode_t status)
{
    unused(client_id);
    unused(conn_id);
    if (status != ERRCODE_SUCC || property == NULL) return;

    /* Per SDK pattern: accept the first property without UUID filtering. */
    if (g_property_handle == 0) {
        g_property_handle = property->handle;
        osal_printk("[SLE_CLIENT] Property: handle=0x%x\r\n", g_property_handle);
    }
}

/* Notification callback — received when master sends LED_SEQ_CMD via notify */
static void ssapc_client_notification_cb(uint8_t client_id, uint16_t conn_id,
                                         ssapc_handle_value_t *data, errcode_t status)
{
    unused(client_id);
    unused(conn_id);
    unused(status);

    if (data == NULL || data->data == NULL) return;

    osal_printk("[SLE_CLIENT] Notification: len=%u\r\n", data->data_len);

    /* ── Handle LED_SEQ_CMD packet ── */
    if (data->data_len >= sizeof(led_sequence_cmd_packet_t)) {
        const led_sequence_cmd_packet_t *seq_cmd =
            (const led_sequence_cmd_packet_t *)data->data;

        if (seq_cmd->magic == SLE_PKT_MAGIC &&
            seq_cmd->packet_type == SLE_PACKET_TYPE_LED_SEQ_CMD) {

            if (!sle_packet_validate_led_sequence_cmd(seq_cmd)) {
                osal_printk("[SLE_CLIENT] LED_SEQ_CMD CRC failed.\r\n");
                sle_peripheral_send_ack(NODE_ID_DEFAULT, seq_cmd->cmd_seq,
                                        REMOTE_ACK_CRC_ERROR, led_controller_get_state());
                return;
            }

            if (seq_cmd->target_node_id != NODE_ID_DEFAULT &&
                seq_cmd->target_node_id != SLE_TARGET_BROADCAST) {
                return; /* Not for us */
            }

            if (seq_cmd->cmd == LED_SEQ_CMD_START) {
                osal_printk("[SLE_CLIENT] → LED_SEQ_START: period=%lu on=%u dur=%lu\r\n",
                            (unsigned long)seq_cmd->period_ms, seq_cmd->on_time_ms,
                            (unsigned long)seq_cmd->duration_ms);

                if (seq_cmd->on_time_ms >= seq_cmd->period_ms) {
                    sle_peripheral_send_ack(NODE_ID_DEFAULT, seq_cmd->cmd_seq,
                                            REMOTE_ACK_PARAM_INVALID, LED_STATE_OFF);
                    return;
                }

                if (led_controller_start_sequence(seq_cmd->cmd_seq, seq_cmd->task_hash,
                                                  seq_cmd->period_ms, seq_cmd->on_time_ms,
                                                  seq_cmd->duration_ms, seq_cmd->start_delay_ms)) {
                    sle_peripheral_send_ack(NODE_ID_DEFAULT, seq_cmd->cmd_seq,
                                            REMOTE_ACK_OK, LED_STATE_BLINKING);
                } else {
                    sle_peripheral_send_ack(NODE_ID_DEFAULT, seq_cmd->cmd_seq,
                                            REMOTE_ACK_PARAM_INVALID, LED_STATE_OFF);
                }
            } else if (seq_cmd->cmd == LED_SEQ_CMD_STOP || seq_cmd->cmd == LED_SEQ_CMD_OFF) {
                osal_printk("[SLE_CLIENT] → LED_SEQ_STOP/OFF\r\n");
                led_controller_stop_sequence();
                sle_peripheral_send_ack(NODE_ID_DEFAULT, seq_cmd->cmd_seq,
                                        REMOTE_ACK_OK, LED_STATE_OFF);
            } else {
                sle_peripheral_send_ack(NODE_ID_DEFAULT, seq_cmd->cmd_seq,
                                        REMOTE_ACK_UNSUPPORTED, led_controller_get_state());
            }
            return;
        }
    }

    /* ── Handle old REMOTE_CMD (WiFi debug backward compat) ── */
    if (data->data_len >= sizeof(remote_light_cmd_packet_t)) {
        const remote_light_cmd_packet_t *cmd =
            (const remote_light_cmd_packet_t *)data->data;

        if (cmd->magic == SLE_PKT_MAGIC &&
            cmd->packet_type == SLE_PACKET_TYPE_REMOTE_CMD) {

            if (!sle_packet_validate_remote_light_cmd(cmd)) {
                osal_printk("[SLE_CLIENT] REMOTE_CMD CRC failed.\r\n");
                sle_peripheral_send_ack(NODE_ID_DEFAULT, cmd->cmd_seq,
                                        REMOTE_ACK_CRC_ERROR, led_controller_get_state());
                return;
            }

            if (cmd->target_node_id != NODE_ID_DEFAULT &&
                cmd->target_node_id != SLE_TARGET_BROADCAST) return;

            osal_printk("[SLE_CLIENT] → REMOTE_CMD (WiFi debug): mode=%u\r\n", cmd->mode);

            if (cmd->mode == REMOTE_LIGHT_MODE_OFF) {
                led_controller_stop_sequence();
                sle_peripheral_send_ack(NODE_ID_DEFAULT, cmd->cmd_seq,
                                        REMOTE_ACK_OK, LED_STATE_OFF);
            } else if (cmd->mode == REMOTE_LIGHT_MODE_ON) {
                led_controller_start_sequence(cmd->cmd_seq, 0, 1000, 500,
                                              cmd->duration_ms, cmd->start_delay_ms);
                sle_peripheral_send_ack(NODE_ID_DEFAULT, cmd->cmd_seq,
                                        REMOTE_ACK_OK, LED_STATE_BLINKING);
            } else if (cmd->mode == REMOTE_LIGHT_MODE_BLINK) {
                uint32_t period_ms = (cmd->freq_hz > 0) ? (1000U / cmd->freq_hz) : 1000U;
                if (period_ms < 10) period_ms = 10;
                uint16_t on_time = cmd->on_time_ms;
                if (on_time == 0 && cmd->duty_percent > 0)
                    on_time = (uint16_t)(period_ms * cmd->duty_percent / 100);
                if (on_time >= period_ms) on_time = period_ms / 2;
                led_controller_start_sequence(cmd->cmd_seq, 0, period_ms, on_time,
                                              cmd->duration_ms, cmd->start_delay_ms);
                sle_peripheral_send_ack(NODE_ID_DEFAULT, cmd->cmd_seq,
                                        REMOTE_ACK_OK, LED_STATE_BLINKING);
            }
        }
    }
}

/* SSAP client find structure complete callback */
static void ssapc_find_structure_cmp_cb(uint8_t client_id, uint16_t conn_id,
                                         ssapc_find_structure_result_t *structure_result,
                                         errcode_t status)
{
    unused(client_id);
    unused(structure_result);
    osal_printk("[SLE_CLIENT] Discovery complete: conn=%u status=%d start_hdl=0x%x prop_hdl=0x%x\r\n",
                conn_id, (int)status, g_service_start_handle, g_property_handle);

    /* Per SDK pattern (sle_speed_client): use service start_hdl directly
     * as the write handle. Property discovery is optional — the SDK
     * speed test writes to start_hdl without calling find_property at all. */
    if (status == ERRCODE_SUCC && g_service_start_handle != 0) {
        if (g_property_handle == 0) {
            g_property_handle = g_service_start_handle + 1;
            osal_printk("[SLE_CLIENT] Inferred property handle: 0x%x\r\n",
                        g_property_handle);
        }
        g_service_ready = true;
        osal_printk("[SLE_CLIENT] Service ready: prop=0x%x\r\n", g_property_handle);
    } else if (!g_service_ready) {
        osal_printk("[SLE_CLIENT] Discovery failed: status=%d, disconnecting\r\n", (int)status);
        sle_disconnect_remote_device(&g_remote_addr);
    }
}

/* Schedule an exchange retry or disconnect when attempts exhausted.
 * Called from both task context (sync failure) and callback context (async failure). */
static void sle_client_start_discovery(uint16_t conn_id)
{
    ssapc_find_structure_param_t find_param = {0};
    find_param.type = SSAP_FIND_TYPE_PRIMARY_SERVICE;
    find_param.start_hdl = 0x0001;
    find_param.end_hdl = 0xFFFF;
    errcode_t ret = ssapc_find_structure(g_ssap_client_id, conn_id, &find_param);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE_CLIENT] Find structure failed: %d\r\n", (int)ret);
        (void)sle_disconnect_remote_device(&g_remote_addr);
    } else {
        osal_printk("[SLE_CLIENT] Service discovery started.\r\n");
    }
}

/* SSAP client write confirm callback */
static void ssapc_write_cfm_cb(uint8_t client_id, uint16_t conn_id,
                                ssapc_write_result_t *write_result, errcode_t status)
{
    unused(client_id);
    unused(write_result);
    if (status != ERRCODE_SUCC) {
        osal_printk("[SLE_CLIENT] Write response: conn=%u status=%d\r\n",
                    conn_id, (int)status);
    }
}

static ssapc_callbacks_t g_ssapc_cbks = {
    .find_structure_cb     = ssapc_find_structure_cb,
    .ssapc_find_property_cbk = ssapc_find_property_cb,
    .find_structure_cmp_cb = ssapc_find_structure_cmp_cb,
    .read_cfm_cb           = NULL,
    .read_by_uuid_cmp_cb   = NULL,
    .write_cfm_cb          = ssapc_write_cfm_cb,
    .exchange_info_cb      = NULL,
    .notification_cb       = ssapc_client_notification_cb,
    .indication_cb         = NULL,
};

/* ============================================================================
 * Connection Callbacks
 * ============================================================================ */

static void sle_client_stack_enable_cb(errcode_t status)
{
    osal_printk("[SLE_CLIENT] Stack enabled, status=%d\r\n", (int)status);
    if (status == ERRCODE_SUCC) {
        /* Set local address AFTER stack is enabled (SDK pattern: sle_speed_client).
         * Setting it before enable_sle() may be overwritten by stack init. */
        errcode_t ret = sle_set_local_addr(&g_local_addr);
        if (ret == ERRCODE_SUCC) {
            g_stack_enabled = true;
        } else {
            osal_printk("[SLE_CLIENT] Set local address failed after enable: %d\r\n", (int)ret);
        }
    }
}

static void sle_client_seek_enable_cb(errcode_t status)
{
    osal_printk("[SLE_CLIENT] Seek enabled, status=%d\r\n", (int)status);
    g_seeking = (status == ERRCODE_SUCC);
}

static void sle_client_seek_disable_cb(errcode_t status)
{
    osal_printk("[SLE_CLIENT] Seek disabled, status=%d\r\n", (int)status);
    g_seeking = false;
    if (status == ERRCODE_SUCC && g_connect_pending && !g_connected && !g_connecting) {
        g_connect_pending = false;
        g_connecting = true;
        errcode_t ret = sle_connect_remote_device(&g_remote_addr);
        if (ret != ERRCODE_SUCC) {
            g_connecting = false;
            osal_printk("[SLE_CLIENT] Connect request failed: %d\r\n", (int)ret);
        }
    }
}

static bool sle_is_target_device(const sle_seek_result_info_t *result)
{
    if (result == NULL) {
        return false;
    }
    if (memcmp(result->addr.addr, g_target_addr, SLE_ADDR_LEN) == 0) {
        return true;
    }
    if (result->data == NULL || result->data_length < 3) {
        return false;
    }

    const uint8_t *data = result->data;
    uint16_t total = result->data_length;
    uint16_t offset = 0;
    while (offset + 2 <= total) {
        uint8_t type = data[offset];
        uint8_t len = data[offset + 1];
        if (offset + 2U + len > total) {
            break;
        }
        const uint8_t *value = &data[offset + 2];
        if (type == SLE_ADV_TYPE_COMPLETE_LIST_OF_16BIT_SERVICE_UUIDS) {
            for (uint16_t i = 0; i + 1 < len; i += 2) {
                if (value[i] == 0x0B && value[i + 1] == 0x06) {
                    return true;
                }
            }
        }
        if (type == SLE_ADV_TYPE_SLB_COMMUNICATION_DOMAIN && len >= TOTAL_CTRL_NAME_LEN &&
            memcmp(value, TOTAL_CTRL_NAME, TOTAL_CTRL_NAME_LEN) == 0) {
            return true;
        }
        offset += 2U + len;
    }
    return false;
}

static void sle_client_seek_result_cb(sle_seek_result_info_t *result)
{
    if (result == NULL || g_connected || g_connecting || g_connect_pending) {
        return;
    }

    if (!sle_is_target_device(result)) {
        return;
    }

    osal_printk("[SLE_CLIENT] Target found: addr=%02X:%02X:%02X:%02X:%02X:%02X rssi=%d\r\n",
                result->addr.addr[5], result->addr.addr[4], result->addr.addr[3],
                result->addr.addr[2], result->addr.addr[1], result->addr.addr[0],
                result->rssi);

    memcpy(&g_remote_addr, &result->addr, sizeof(g_remote_addr));
    g_connect_pending = true;
    errcode_t ret = sle_stop_seek();
    if (ret != ERRCODE_SUCC) {
        g_connect_pending = false;
        osal_printk("[SLE_CLIENT] Stop seek failed: %d\r\n", (int)ret);
    }
}

static void sle_client_connect_state_cb(uint16_t conn_id, const sle_addr_t *addr,
                                         sle_acb_state_t conn_state,
                                         sle_pair_state_t pair_state,
                                         sle_disc_reason_t disc_reason)
{
    unused(disc_reason);

    osal_printk("[SLE_CLIENT] Conn state: conn=%u state=%d\r\n", conn_id, (int)conn_state);

    if (conn_state == SLE_ACB_STATE_CONNECTED) {
        g_connecting = false;
        g_connect_pending = false;
        g_connected = true;
        g_seeking = false;
        g_server_conn_id = conn_id;
        g_service_ready = false;
        g_service_start_handle = 0;
        g_property_handle = 0;
        sensor_manager_update_sle_state(SLE_STATE_CONNECTED);
        if (addr != NULL) {
            memcpy(&g_remote_addr, addr, sizeof(g_remote_addr));
        }
        if (pair_state == SLE_PAIR_NONE) {
            osal_printk("[SLE_CLIENT] Connected! Pairing with server...\r\n");
            errcode_t ret = sle_pair_remote_device(&g_remote_addr);
            if (ret != ERRCODE_SUCC) {
                osal_printk("[SLE_CLIENT] Pair request failed: %d\r\n", (int)ret);
            }
        } else {
            osal_printk("[SLE_CLIENT] Connected and paired. Discovering services...\r\n");
            sle_client_start_discovery(conn_id);
        }
    } else if (conn_state == SLE_ACB_STATE_DISCONNECTED) {
        g_connecting = false;
        g_connect_pending = false;
        g_connected = false;
        g_seeking = false;
        g_service_ready = false;
        g_server_conn_id = 0xFFFF;
        g_service_start_handle = 0;
        g_property_handle = 0;
#if CONFIG_LED_SAFE_OFF_ON_SLE_DISCONNECT
        /* Fail-safe: prevent high-current IR LED from running indefinitely on link loss */
        led_controller_stop_sequence();
#endif
        sensor_manager_update_sle_state(SLE_STATE_ADVERTISING);
        osal_printk("[SLE_CLIENT] Disconnected. Will re-seek in %lums.\r\n",
                    (unsigned long)CONFIG_SLE_RECONNECT_DELAY_MS);
    }
}

static void sle_client_auth_complete_cb(uint16_t conn_id, const sle_addr_t *addr,
                                        errcode_t status, const sle_auth_info_evt_t *evt)
{
    unused(conn_id);
    unused(evt);
    if (status != ERRCODE_SUCC && addr != NULL) {
        osal_printk("[SLE_CLIENT] Auth failed: %d\r\n", (int)status);
        (void)sle_remove_paired_remote_device(addr);
        (void)sle_disconnect_remote_device(addr);
    }
}

static void sle_client_pair_complete_cb(uint16_t conn_id, const sle_addr_t *addr,
                                        errcode_t status)
{
    osal_printk("[SLE_CLIENT] Pair complete: conn=%u status=%d\r\n", conn_id, (int)status);
    if (status == ERRCODE_SUCC && conn_id == g_server_conn_id) {
        sle_client_start_discovery(conn_id);
    } else if (addr != NULL) {
        (void)sle_remove_paired_remote_device(addr);
        (void)sle_disconnect_remote_device(addr);
    }
}

static void sle_client_read_rssi_cb(uint16_t conn_id, int8_t rssi, errcode_t status)
{
    if (status == ERRCODE_SUCC && conn_id == g_server_conn_id) {
        g_latest_rssi = rssi;
    }
}

static sle_announce_seek_callbacks_t g_seek_cbks = {
    .sle_enable_cb       = sle_client_stack_enable_cb,
    .sle_disable_cb      = NULL,
    .announce_enable_cb  = NULL,
    .announce_disable_cb = NULL,
    .announce_terminal_cb = NULL,
    .announce_remove_cb  = NULL,
    .seek_enable_cb      = sle_client_seek_enable_cb,
    .seek_disable_cb     = sle_client_seek_disable_cb,
    .seek_result_cb      = sle_client_seek_result_cb,
    .sle_dfr_cb          = NULL,
};

static sle_connection_callbacks_t g_client_conn_cbks = {
    .connect_state_changed_cb     = sle_client_connect_state_cb,
    .connect_param_update_req_cb  = NULL,
    .connect_param_update_cb      = NULL,
    .auth_complete_cb             = sle_client_auth_complete_cb,
    .pair_complete_cb             = sle_client_pair_complete_cb,
    .read_rssi_cb                 = sle_client_read_rssi_cb,
    .low_latency_cb               = NULL,
    .set_phy_cb                   = NULL,
    .pair_remove_cb               = NULL,
};

/* ============================================================================
 * Seek Helpers
 * ============================================================================ */

static void sle_start_seeking(void)
{
    /* Guard: don't seek while connected, already seeking, or connection in progress */
    if (g_connected || g_seeking || g_connecting || g_connect_pending) {
        return;
    }

    sle_seek_param_t param = {0};
    param.own_addr_type = 0;
    param.filter_duplicates = 0;
    param.seek_filter_policy = 0;
    param.seek_phys = 1;
    /* Active scanning (SLE_SEEK_ACTIVE) to also receive scan response data,
     * which contains the TOTAL_CTRL device name for fallback matching. */
    param.seek_type[0] = 1;
    param.seek_interval[0] = CONFIG_SLE_SEEK_INTERVAL;
    param.seek_window[0] = CONFIG_SLE_SEEK_WINDOW;

    errcode_t ret = sle_set_seek_param(&param);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE_CLIENT] Seek param setup failed: %d\r\n", (int)ret);
        return;
    }

    ret = sle_start_seek();
    if (ret == ERRCODE_SUCC) {
        osal_printk("[SLE_CLIENT] Seek started — scanning for TOTAL_CTRL...\r\n");
    } else {
        osal_printk("[SLE_CLIENT] Seek start failed: %d\r\n", (int)ret);
    }
}

/* ============================================================================
 * SSAP Client Write Helper (shared by ACK and status)
 * ============================================================================ */

static bool ssapc_write_data(const uint8_t *data, uint16_t len)
{
    if (!g_connected || g_server_conn_id == 0xFFFF) {
        return false;
    }
    if (!g_service_ready) {
        osal_printk("[SLE_CLIENT] Service not ready, cannot write.\r\n");
        return false;
    }

    ssapc_write_param_t write_param = {0};
    write_param.handle = g_property_handle;
    write_param.type = SSAP_PROPERTY_TYPE_VALUE;
    write_param.data = (uint8_t *)data;
    write_param.data_len = len;

    errcode_t ret = ssapc_write_req(g_ssap_client_id, g_server_conn_id, &write_param);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE_CLIENT] Write failed: %d\r\n", (int)ret);
        return false;
    }
    return true;
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void sle_peripheral_client_init(void)
{
    errcode_t ret;

    osal_printk("[SLE_CLIENT] Initializing peripheral client (node %u)...\r\n",
                NODE_ID_DEFAULT);

    /* 1. Register SLE callbacks */
    sle_announce_seek_register_callbacks(&g_seek_cbks);
    sle_connection_register_callbacks(&g_client_conn_cbks);

    /* 2. Register callbacks before enabling SLE, as in the SDK client. */
    ssapc_register_callbacks(&g_ssapc_cbks);

    /* 3. The enable callback sets the local address, following the SDK client. */
    enable_sle();
    for (uint8_t retry = 0; retry < 20 && !g_stack_enabled; retry++) {
        osal_msleep(100);
    }
    if (!g_stack_enabled) {
        osal_printk("[SLE_CLIENT] Stack enable timeout.\r\n");
        return;
    }

    /* 4. Register the SSAP client before the client task starts scanning. */
    ret = ssapc_register_client((sle_uuid_t *)&g_app_uuid, &g_ssap_client_id);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE_CLIENT] SSAP client register failed: %d\r\n", (int)ret);
        return;
    }

    g_initialized = true;
    osal_printk("[SLE_CLIENT] Init complete. ssap_client_id=%u\r\n", g_ssap_client_id);
}

bool sle_peripheral_is_connected(void)
{
    return g_connected && g_service_ready;
}

bool sle_peripheral_send_ack(uint16_t node_id, uint32_t cmd_seq,
                             uint8_t result, uint8_t light_state)
{
    remote_light_ack_packet_t ack;
    memset(&ack, 0, sizeof(ack));

    ack.magic = SLE_PKT_MAGIC;
    ack.version = SLE_PKT_VERSION;
    ack.packet_type = SLE_PACKET_TYPE_REMOTE_ACK;
    ack.length = sizeof(remote_light_ack_packet_t) -
                 sizeof(ack.magic) - sizeof(ack.version) -
                 sizeof(ack.packet_type) - sizeof(ack.length);
    ack.cmd_seq = cmd_seq;
    ack.node_id = node_id;
    ack.result = result;
    ack.light_state = light_state;
    ack.timestamp_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);

    uint32_t crc_len = sizeof(remote_light_ack_packet_t) - sizeof(uint16_t);
    ack.crc16 = sle_calc_crc16(0xFFFF, (const uint8_t *)&ack, crc_len);

    osal_printk("[SLE_CLIENT] ACK → seq=%lu result=%u led=%u\r\n",
                (unsigned long)cmd_seq, result, light_state);

    return ssapc_write_data((const uint8_t *)&ack, sizeof(ack));
}

bool sle_peripheral_send_status(const remote_node_status_packet_t *status)
{
    if (status == NULL) return false;

    osal_printk("[SLE_CLIENT] STATUS → node=%u led=%u\r\n",
                status->node_id, status->led_state);

    return ssapc_write_data((const uint8_t *)status,
                            sizeof(remote_node_status_packet_t));
}

/* ============================================================================
 * SLE Client Task — keep-alive, re-seek on disconnect
 * ============================================================================ */

void *sle_client_task(const char *arg)
{
    unused(arg);

    osal_printk("[SLE_CLIENT] Task started.\r\n");

    /* Initial seek after a short delay to let stack settle */
    osal_msleep(1000);
    if (!g_connected) {
        sle_start_seeking();
    }

    while (1) {
        if (!g_connected) {
            /* Re-seek after disconnect */
            sle_start_seeking();
            osal_msleep(CONFIG_SLE_RECONNECT_DELAY_MS);
        } else {
            osal_msleep(1000);
        }
    }

    return NULL;
}

/* ============================================================================
 * Remote Status Task — periodic telemetry
 * ============================================================================ */

void *sle_remote_status_task(const char *arg)
{
    unused(arg);

    osal_printk("[SLE_STATUS] Task started.\r\n");
    osal_msleep(3000);

    while (1) {
        if (g_connected && g_service_ready) {
            remote_node_status_packet_t status;
            memset(&status, 0, sizeof(status));

            status.magic = SLE_PKT_MAGIC;
            status.version = SLE_PKT_VERSION;
            status.packet_type = SLE_PACKET_TYPE_REMOTE_STATUS;
            status.length = sizeof(remote_node_status_packet_t) -
                           sizeof(status.magic) - sizeof(status.version) -
                           sizeof(status.packet_type) - sizeof(status.length);

            status.seq = g_status_seq++;
            status.node_id = NODE_ID_DEFAULT;
            status.online = 1;
            status.rssi = g_latest_rssi;
            status.led_state = led_controller_get_state();
            status.last_cmd_seq = led_controller_get_last_cmd_seq();
            status.uptime_ms = (uint32_t)(uapi_tcxo_get_us() / 1000ULL);

            /* ── Sensor cache snapshot from SensorTask ── */
            {
                system_status_t sys;
                if (sensor_manager_get_status_snapshot(&sys)) {
                    status.solar_mv = (uint16_t)(sys.power.dc_bus_v * 1000.0f);
                    status.solar_ma = (int16_t)(sys.power.dc_current_a * 1000.0f);
                    status.battery_mv = (uint16_t)(sys.power.ups_bus_v * 1000.0f);
                    status.system_ma = (int16_t)(sys.power.ups_current_a * 1000.0f);
                    status.sys3v3_mv = (uint16_t)(sys.power.sys3v3_v * 1000.0f);
                    status.sys3v3_ma = (int16_t)(sys.power.sys3v3_current_a * 1000.0f);

                    if (sys.env.internal_valid) {
                        status.board_temp_c_x100 = (int16_t)(sys.env.internal_temp_c * 100.0f);
                        status.board_rh_x100 = (uint16_t)(sys.env.internal_rh * 100.0f);
                    }

                    status.acc_x_mg = sys.imu.acc_x_mg;
                    status.acc_y_mg = sys.imu.acc_y_mg;
                    status.acc_z_mg = sys.imu.acc_z_mg;
                    status.gyro_x_mdps = sys.imu.gyro_x_mdps;
                    status.gyro_y_mdps = sys.imu.gyro_y_mdps;
                    status.gyro_z_mdps = sys.imu.gyro_z_mdps;
                    status.imu_valid = sys.imu.valid ? 1 : 0;
                }
            }
/* ── BQ24650 charger GPIOs ── */
            {
                gpio_level_t level1 = uapi_gpio_get_val(PIN_CHG_STAT1);
                gpio_level_t level2 = uapi_gpio_get_val(PIN_CHG_STAT2);
                gpio_level_t level_dis = uapi_gpio_get_val(PIN_CHG_DIS);

                status.chg_stat1_level = (level1 == GPIO_LEVEL_HIGH) ? 1 : 0;
                status.chg_stat2_level = (level2 == GPIO_LEVEL_HIGH) ? 1 : 0;
                status.charger_disable_cmd = (level_dis == GPIO_LEVEL_HIGH) ? 1 : 0;

                /* BQ24650 STAT1/STAT2 are active-low open-drain outputs.
                 * GPIO LOW means the corresponding STAT output is ON.
                 * TI table: ON/OFF=charging, OFF/ON=complete,
                 * OFF/OFF=suspend/OVP/sleep/battery absent. ON/ON is not a
                 * defined normal state and is treated as a fault. */
                if (!status.chg_stat1_level && status.chg_stat2_level) {
                    status.charger_state = CHARGER_STATE_CHARGING;
                } else if (status.chg_stat1_level && !status.chg_stat2_level) {
                    status.charger_state = CHARGER_STATE_FULL;
                } else if (status.chg_stat1_level && status.chg_stat2_level) {
                    status.charger_state = CHARGER_STATE_STANDBY;
                } else {
                    status.charger_state = CHARGER_STATE_FAULT;
                }
            }

            /* ── Fault flags ── */
            status.fault_flags = sensor_manager_get_faults();

            /* ── CRC ── */
            uint32_t crc_len = sizeof(remote_node_status_packet_t) - sizeof(uint16_t);
            status.crc16 = sle_calc_crc16(0xFFFF, (const uint8_t *)&status, crc_len);

            sle_peripheral_send_status(&status);

            /* The result is delivered through sle_client_read_rssi_cb and is
             * included in the next status packet. */
            (void)sle_read_remote_device_rssi(g_server_conn_id);
        }

        osal_msleep(CONFIG_REMOTE_STATUS_PERIOD_MS);
    }

    return NULL;
}


