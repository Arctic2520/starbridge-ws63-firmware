/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: SLE main controller for total_control.
 *              Implements SLE server with SSAP service for status data broadcast.
 *              Connection-oriented 1-to-1 mode for remote light control.
 */

#include "app_init.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include "tcxo.h"
#include <string.h>
#include "sle_common.h"
#include "sle_errcode.h"
#include "sle_ssap_server.h"
#include "sle_ssap_stru.h"
#include "sle_connection_manager.h"
#include "sle_device_discovery.h"
#include "board_bmh63_pins.h"
#include "sle_main_controller.h"
#include "sle_packet.h"
#include "node_registry.h"
#include "sensor_manager.h"
#include "../uart/ss928_uart.h"
#include "../control/measure_sequence.h"

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_SLE_TX_POWER
#define CONFIG_SLE_TX_POWER              20
#endif
#ifndef CONFIG_SLE_ANNOUNCE_INTERVAL_MIN
#define CONFIG_SLE_ANNOUNCE_INTERVAL_MIN 200
#endif
#ifndef CONFIG_SLE_ANNOUNCE_INTERVAL_MAX
#define CONFIG_SLE_ANNOUNCE_INTERVAL_MAX 200
#endif
#ifndef CONFIG_SLE_CONN_INTERVAL_MIN
#define CONFIG_SLE_CONN_INTERVAL_MIN     20
#endif
#ifndef CONFIG_SLE_CONN_INTERVAL_MAX
#define CONFIG_SLE_CONN_INTERVAL_MAX     20
#endif
#ifndef CONFIG_SLE_CONN_LATENCY
#define CONFIG_SLE_CONN_LATENCY          0
#endif
#ifndef CONFIG_SLE_CONN_TIMEOUT
#define CONFIG_SLE_CONN_TIMEOUT          500
#endif
#ifndef CONFIG_SLE_STATUS_PACKET_INTERVAL_MS
#define CONFIG_SLE_STATUS_PACKET_INTERVAL_MS 1000
#endif
#ifndef CONFIG_SLE_MAX_CONNECTIONS
#define CONFIG_SLE_MAX_CONNECTIONS       1
#endif

#define MAX_CONNECTIONS                  CONFIG_SLE_MAX_CONNECTIONS

/* SLE advertising constants */
#ifndef SLE_ADV_HANDLE_DEFAULT
#define SLE_ADV_HANDLE_DEFAULT           1
#endif
#ifndef SLE_ADV_CHANNEL_MAP_DEFAULT
#define SLE_ADV_CHANNEL_MAP_DEFAULT      0x07  /* Channels 37, 38, 39 */
#endif

/* Sentinel value for "no remote connection" */
#define SLE_INVALID_CONN_ID              0xFFFF

/* ============================================================================
 * Static State
 * ============================================================================ */
static bool g_sle_enabled = false;
static uint16_t g_conn_id[MAX_CONNECTIONS] = {0};
static uint8_t g_conn_count = 0;
static uint8_t g_server_id = 0;
static uint16_t g_service_handle = 0;
static uint16_t g_property_handle = 0;

/* 1-to-1 remote node tracking */
static uint16_t g_remote_conn_id = SLE_INVALID_CONN_ID;
static bool g_remote_connected = false;

/* SLE local address */
static sle_addr_t g_local_addr = {
    .type = 0,
    .addr = {0x11, 0x22, 0x33, 0x44, 0x55, 0x67}
};

/* ============================================================================
 * SSAP Server Callbacks
 * ============================================================================ */

static void ssaps_read_request_cb(uint8_t server_id, uint16_t conn_id,
                                   ssaps_req_read_cb_t *read_cb_para, errcode_t status)
{
    unused(server_id);
    unused(conn_id);
    unused(read_cb_para);
    osal_printk("[SLE-SSAP] Read request, status=%d\r\n", (int)status);
}

static void ssaps_write_request_cb(uint8_t server_id, uint16_t conn_id,
                                    ssaps_req_write_cb_t *write_cb_para, errcode_t status)
{
    unused(server_id);
    unused(conn_id);
    if (write_cb_para != NULL && write_cb_para->value != NULL) {
        osal_printk("[SLE-SSAP] Write request, len=%u, status=%d\r\n",
                    write_cb_para->length, (int)status);

        /* Check for remote ACK packet (old format from remote_light_cmd) */
        if (write_cb_para->length >= sizeof(remote_light_ack_packet_t)) {
            const remote_light_ack_packet_t *ack =
                (const remote_light_ack_packet_t *)write_cb_para->value;
            if (ack->magic == SLE_PKT_MAGIC && ack->packet_type == SLE_PACKET_TYPE_REMOTE_ACK) {
                if (!sle_packet_validate_remote_ack(ack)) {
                    osal_printk("[SLE-SSAP] Remote ACK CRC failed.\r\n");
                    return;
                }
                osal_printk("[SLE-SSAP] Remote ACK: cmd_seq=%u node=%u result=%u state=%u\r\n",
                            (unsigned int)ack->cmd_seq, ack->node_id,
                            ack->result, ack->light_state);
                sensor_manager_update_remote_ack_seq(ack->cmd_seq);
                sensor_manager_update_remote_light_state(ack->light_state);

                /* Update node registry */
                node_registry_on_ack(ack);

                /* Enqueue sequence_event asynchronously to avoid blocking SLE stack callback */
                char cur_task_id[SS928_TASK_ID_MAX_LEN];
                measure_sequence_copy_task_id(cur_task_id, sizeof(cur_task_id));
                ss928_uart_enqueue_sequence_event(cur_task_id,
                    "remote_led_ack", ack->node_id, ack->cmd_seq,
                    (ack->result == REMOTE_ACK_OK), ack->light_state);
            }
        }

        /* Check for remote node status packet */
        if (write_cb_para->length >= sizeof(remote_node_status_packet_t)) {
            const remote_node_status_packet_t *remote_status =
                (const remote_node_status_packet_t *)write_cb_para->value;
            if (remote_status->magic == SLE_PKT_MAGIC &&
                remote_status->packet_type == SLE_PACKET_TYPE_REMOTE_STATUS) {
                if (!sle_packet_validate_remote_status(remote_status)) {
                    osal_printk("[SLE-SSAP] Remote status CRC failed.\r\n");
                    return;
                }
                osal_printk("[SLE-SSAP] Remote status from node=%u led=%u rssi=%d\r\n",
                            remote_status->node_id, remote_status->led_state,
                            (int)remote_status->rssi);
                node_registry_on_status(remote_status);
            }
        }
    }
}

static ssaps_callbacks_t g_ssaps_cbks = {
    .add_service_cb = NULL,
    .add_property_cb = NULL,
    .add_descriptor_cb = NULL,
    .start_service_cb = NULL,
    .delete_all_service_cb = NULL,
    .read_request_cb = ssaps_read_request_cb,
    .read_by_uuid_request_cb = NULL,
    .write_request_cb = ssaps_write_request_cb,
    .mtu_changed_cb = NULL,
    .indicate_cfm_cb = NULL,
};

/* ============================================================================
 * Announce / Seek Callbacks
 * ============================================================================ */

static void sle_stack_enable_cb(errcode_t status)
{
    osal_printk("[SLE] Stack enabled, status=%d\r\n", (int)status);
    if (status == ERRCODE_SUCC) {
        g_sle_enabled = true;
        sensor_manager_update_sle_state(SLE_STATE_ADVERTISING);
    }
}

static void sle_announce_enable_cb(uint32_t announce_id, errcode_t status)
{
    unused(announce_id);
    osal_printk("[SLE] Announce enabled, status=%d\r\n", (int)status);
    if (status == ERRCODE_SUCC) {
        sensor_manager_update_sle_state(SLE_STATE_ADVERTISING);
    }
}

static void sle_announce_disable_cb(uint32_t announce_id, errcode_t status)
{
    unused(announce_id);
    osal_printk("[SLE] Announce disabled, status=%d\r\n", (int)status);
}

static sle_announce_seek_callbacks_t g_announce_cbks = {
    .sle_enable_cb = sle_stack_enable_cb,
    .sle_disable_cb = NULL,
    .announce_enable_cb = sle_announce_enable_cb,
    .announce_disable_cb = sle_announce_disable_cb,
    .announce_terminal_cb = NULL,
    .announce_remove_cb = NULL,
    .seek_enable_cb = NULL,
    .seek_disable_cb = NULL,
    .seek_result_cb = NULL,
    .sle_dfr_cb = NULL,
};

/* ============================================================================
 * Connection Callbacks
 * ============================================================================ */

static void sle_connect_state_changed_cb(uint16_t conn_id, const sle_addr_t *addr,
                                          sle_acb_state_t conn_state,
                                          sle_pair_state_t pair_state,
                                          sle_disc_reason_t disc_reason)
{
    unused(addr);
    unused(pair_state);
    unused(disc_reason);

    osal_printk("[SLE-CONN] State changed: conn=%u, state=%d, disc=%d\r\n",
                conn_id, (int)conn_state, (int)disc_reason);

    if (conn_state == SLE_ACB_STATE_CONNECTED) {
        /* 1-to-1: only track the first connection as remote node */
        if (g_conn_count == 0) {
            g_conn_id[0] = conn_id;
            g_conn_count = 1;
            g_remote_conn_id = conn_id;
            g_remote_connected = true;
            sensor_manager_clear_fault(FAULT_SLE_DISCONNECTED);
            sensor_manager_update_sle_state(SLE_STATE_CONNECTED);
            /* Register with node registry (default node_id=1 for 1-to-1) */
            node_registry_on_connected(conn_id, 1);
            osal_printk("[SLE-CONN] Remote node connected (conn_id=%u)\r\n", conn_id);
        } else {
            osal_printk("[SLE-CONN] Second connection rejected (conn_id=%u), only 1-to-1 supported\r\n",
                        conn_id);
            if (addr != NULL) {
                (void)sle_disconnect_remote_device(addr);
            }
        }
    } else if (conn_state == SLE_ACB_STATE_DISCONNECTED) {
        if (conn_id == g_remote_conn_id) {
            g_remote_conn_id = SLE_INVALID_CONN_ID;
            g_remote_connected = false;
            g_conn_count = 0;
            g_conn_id[0] = 0;
            sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
            sensor_manager_update_sle_state(SLE_STATE_ADVERTISING);
            /* Notify node registry */
            node_registry_on_disconnected(conn_id);
            osal_printk("[SLE-CONN] Remote node disconnected (conn_id=%u)\r\n", conn_id);
        }

        if (g_sle_enabled) {
            osal_msleep(100);
            sle_start_announce(SLE_ADV_HANDLE_DEFAULT);
        }
    }
}

static void sle_pair_complete_cb(uint16_t conn_id, const sle_addr_t *addr,
                                  errcode_t status)
{
    unused(conn_id);
    unused(addr);
    unused(status);
}

static void sle_connect_param_update_cb(uint16_t conn_id, errcode_t status,
                                         const sle_connection_param_update_evt_t *param)
{
    unused(conn_id);
    unused(status);
    unused(param);
}

static sle_connection_callbacks_t g_conn_cbks = {
    .connect_state_changed_cb = sle_connect_state_changed_cb,
    .connect_param_update_req_cb = NULL,
    .connect_param_update_cb = sle_connect_param_update_cb,
    .auth_complete_cb = NULL,
    .pair_complete_cb = sle_pair_complete_cb,
    .read_rssi_cb = NULL,
    .low_latency_cb = NULL,
    .set_phy_cb = NULL,
    .pair_remove_cb = NULL,
};

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

static void sle_setup_announce_param(void)
{
    sle_announce_param_t param = {0};

    param.announce_mode = SLE_ANNOUNCE_MODE_CONNECTABLE_SCANABLE;
    param.announce_handle = SLE_ADV_HANDLE_DEFAULT;
    param.announce_gt_role = SLE_ANNOUNCE_ROLE_T_CAN_NEGO;
    param.announce_level = SLE_ANNOUNCE_LEVEL_NORMAL;
    param.announce_channel_map = SLE_ADV_CHANNEL_MAP_DEFAULT;
    param.announce_interval_min = CONFIG_SLE_ANNOUNCE_INTERVAL_MIN;
    param.announce_interval_max = CONFIG_SLE_ANNOUNCE_INTERVAL_MAX;
    param.conn_interval_min = CONFIG_SLE_CONN_INTERVAL_MIN;
    param.conn_interval_max = CONFIG_SLE_CONN_INTERVAL_MAX;
    param.conn_max_latency = CONFIG_SLE_CONN_LATENCY;
    param.conn_supervision_timeout = CONFIG_SLE_CONN_TIMEOUT;
    param.announce_tx_power = CONFIG_SLE_TX_POWER;
    param.own_addr.type = 0;
    memcpy(param.own_addr.addr, g_local_addr.addr, SLE_ADDR_LEN);

    sle_set_announce_param(SLE_ADV_HANDLE_DEFAULT, &param);
}

static void sle_setup_announce_data(void)
{
    static uint8_t announce_data[] = {
        0x01, 0x01, SLE_ANNOUNCE_LEVEL_NORMAL,
        0x05, 0x02, 0x0B, 0x06
    };

    static uint8_t scan_rsp_data[] = {
        0x0C, 0x01, CONFIG_SLE_TX_POWER,
        0x0D, 0x10,
        'T','O','T','A','L','_','C','T','R','L','\0','\0','\0'
    };

    sle_announce_data_t adv_data = {0};
    adv_data.announce_data_len = sizeof(announce_data);
    adv_data.announce_data = announce_data;
    adv_data.seek_rsp_data_len = sizeof(scan_rsp_data);
    adv_data.seek_rsp_data = scan_rsp_data;

    sle_set_announce_data(SLE_ADV_HANDLE_DEFAULT, &adv_data);
}

static errcode_t sle_register_ssap_service(void)
{
    errcode_t ret;

    sle_uuid_t service_uuid;
    service_uuid.len = SLE_UUID_LEN;
    service_uuid.uuid[0] = 0xFB;
    service_uuid.uuid[1] = 0x34;
    service_uuid.uuid[2] = 0x9B;
    service_uuid.uuid[3] = 0x5F;
    service_uuid.uuid[4] = 0x80;
    service_uuid.uuid[5] = 0x00;
    service_uuid.uuid[6] = 0x00;
    service_uuid.uuid[7] = 0x80;
    service_uuid.uuid[8] = 0x00;
    service_uuid.uuid[9] = 0x10;
    service_uuid.uuid[10] = 0x00;
    service_uuid.uuid[11] = 0x00;
    service_uuid.uuid[12] = 0x0B;
    service_uuid.uuid[13] = 0x06;
    service_uuid.uuid[14] = 0x00;
    service_uuid.uuid[15] = 0x00;

    ret = ssaps_register_server(&service_uuid, &g_server_id);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE-SSAP] Register server failed: %d\r\n", ret);
        return ret;
    }

    ret = ssaps_add_service_sync(g_server_id, &service_uuid, true, &g_service_handle);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE-SSAP] Add service failed: %d\r\n", ret);
        return ret;
    }

    ssaps_property_info_t prop_info = {0};
    ssaps_desc_info_t descriptor = {0};
    uint8_t notify_enabled[] = {0x01, 0x00};
    prop_info.uuid.len = SLE_UUID_LEN;
    memcpy(prop_info.uuid.uuid, service_uuid.uuid, SLE_UUID_LEN);
    prop_info.permissions = SSAP_PERMISSION_READ | SSAP_PERMISSION_WRITE;
    prop_info.operate_indication = SSAP_OPERATE_INDICATION_BIT_NOTIFY |
                                    SSAP_OPERATE_INDICATION_BIT_READ |
                                    SSAP_OPERATE_INDICATION_BIT_WRITE;
    prop_info.value_len = 0;
    prop_info.value = NULL;

    ret = ssaps_add_property_sync(g_server_id, g_service_handle, &prop_info, &g_property_handle);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE-SSAP] Add property failed: %d\r\n", ret);
        return ret;
    }

    descriptor.permissions = SSAP_PERMISSION_READ | SSAP_PERMISSION_WRITE;
    descriptor.operate_indication = SSAP_OPERATE_INDICATION_BIT_READ |
                                    SSAP_OPERATE_INDICATION_BIT_WRITE;
    descriptor.type = SSAP_DESCRIPTOR_USER_DESCRIPTION;
    descriptor.value = notify_enabled;
    descriptor.value_len = sizeof(notify_enabled);

    ret = ssaps_add_descriptor_sync(g_server_id, g_service_handle,
                                    g_property_handle, &descriptor);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE-SSAP] Add notify descriptor failed: %d\r\n", ret);
        return ret;
    }

    ret = ssaps_start_service(g_server_id, g_service_handle);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE-SSAP] Start service failed: %d\r\n", ret);
        return ret;
    }

    osal_printk("[SLE-SSAP] Service registered (server=%u, svc=%u, prop=%u).\r\n",
                g_server_id, g_service_handle, g_property_handle);

    return ERRCODE_SUCC;
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void sle_main_controller_init(void)
{
    errcode_t ret;

    osal_printk("[SLE] Main controller init (1-to-1 mode)...\r\n");

    sle_set_local_addr(&g_local_addr);

    sle_announce_seek_register_callbacks(&g_announce_cbks);
    sle_connection_register_callbacks(&g_conn_cbks);
    ssaps_register_callbacks(&g_ssaps_cbks);

    enable_sle();
    for (uint8_t retry = 0; retry < 20 && !g_sle_enabled; retry++) {
        osal_msleep(100);
    }
    if (!g_sle_enabled) {
        osal_printk("[SLE] Stack enable timeout.\r\n");
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        sensor_manager_update_sle_state(SLE_STATE_ERROR);
        return;
    }

    ret = sle_register_ssap_service();
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE] SSAP service registration failed: %d\r\n", ret);
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        sensor_manager_update_sle_state(SLE_STATE_ERROR);
        return;
    }

    sle_setup_announce_param();
    sle_setup_announce_data();

    ssap_exchange_info_t exchange_info = {0};
    exchange_info.mtu_size = 247;
    exchange_info.version = 1;
    ssaps_set_info(g_server_id, &exchange_info);

    g_sle_enabled = true;
    sensor_manager_update_sle_state(SLE_STATE_ADVERTISING);

    ret = sle_start_announce(SLE_ADV_HANDLE_DEFAULT);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE] Start announce failed: %d\r\n", ret);
    }

    osal_printk("[SLE] advertising started (addr: %02X:%02X:%02X:%02X:%02X:%02X).\r\n",
                g_local_addr.addr[5], g_local_addr.addr[4], g_local_addr.addr[3],
                g_local_addr.addr[2], g_local_addr.addr[1], g_local_addr.addr[0]);
}

bool sle_is_connected(void)
{
    return (g_conn_count > 0);
}

bool sle_is_remote_connected(void)
{
    return g_remote_connected;
}

uint16_t sle_get_remote_conn_id(void)
{
    return g_remote_conn_id;
}

bool sle_send_packet(const uint8_t *pkt, uint16_t len)
{
    if (pkt == NULL || len == 0) {
        return false;
    }

    if (!g_sle_enabled) {
        osal_printk("[SLE] SLE not enabled, send failed.\r\n");
        return false;
    }

    if (!g_remote_connected || g_remote_conn_id == SLE_INVALID_CONN_ID) {
        osal_printk("[SLE] No remote node connected, send failed.\r\n");
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        return false;
    }

    ssaps_ntf_ind_t param = {0};
    param.handle = g_property_handle;
    param.type = SSAP_PROPERTY_TYPE_VALUE;
    param.value = (uint8_t *)pkt;
    param.value_len = len;

    errcode_t ret = ssaps_notify_indicate(g_server_id, g_remote_conn_id, &param);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[SLE] notify failed ret=%d\r\n", (int)ret);
        sensor_manager_set_fault(FAULT_SLE_DISCONNECTED);
        return false;
    }

    sensor_manager_clear_fault(FAULT_SLE_DISCONNECTED);
    return true;
}

bool sle_send_packet_to_node(uint16_t node_id, const uint8_t *pkt, uint16_t len)
{
    /* In single-connection mode, node_id is ignored.
     * When multi-node is enabled, look up the conn_id for this node_id. */
    (void)node_id;
    return sle_send_packet(pkt, len);
}

bool sle_broadcast_packet(const uint8_t *pkt, uint16_t len)
{
    /* In single-connection mode, broadcast = send to the one connected node.
     * When multi-node is enabled, iterate all conn_id[] entries. */
    return sle_send_packet(pkt, len);
}

/* ============================================================================
 * SLE Task
 * ============================================================================ */

void *sle_task(const char *arg)
{
    unused(arg);
    uint32_t seq = 0;

    osal_printk("[SLE] Task started.\r\n");
    osal_msleep(500);

    while (1) {
        if (!g_sle_enabled) {
            osal_msleep(100);
            continue;
        }

        if (g_remote_connected) {
            system_status_t sys_status;
            if (sensor_manager_get_status_snapshot(&sys_status)) {
                main_status_packet_t pkt;
                sle_packet_build_status(&pkt, seq, &sys_status);
                sle_send_packet((const uint8_t *)&pkt, sizeof(pkt));

                if (sys_status.fault_flags != FAULT_NONE) {
                    main_status_packet_t alert_pkt;
                    sle_packet_build_alert(&alert_pkt, sys_status.fault_flags, &sys_status);
                    sle_send_packet((const uint8_t *)&alert_pkt, sizeof(alert_pkt));
                }
            }
        }

        seq++;
        osal_msleep(CONFIG_SLE_STATUS_PACKET_INTERVAL_MS);
    }

    return NULL;
}
