/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: WiFi SoftAP main controller for total_control.
 *              Real implementation based on PWM/motor_wifi_softap.c
 *              and application/samples/wifi/softap_sample/softap_sample.c
 */

#include "soc_osal.h"
#include "common_def.h"
#include <string.h>
#include "lwip/netifapi.h"
#include "wifi_hotspot.h"
#include "wifi_hotspot_config.h"
#include "td_base.h"
#include "td_type.h"
#include "stdlib.h"
#include "cmsis_os2.h"
#include "wifi_main_controller.h"
#include "sensor_manager.h"

/* ============================================================================
 * Constants (mirrors PWM/motor_wifi_softap.c structure)
 * ============================================================================ */
#ifndef CONFIG_WIFI_AP_SSID
#define CONFIG_WIFI_AP_SSID             "TotalControl"
#endif
#ifndef CONFIG_WIFI_AP_PASSWORD
#define CONFIG_WIFI_AP_PASSWORD         "12345678"
#endif
#ifndef CONFIG_WIFI_AP_CHANNEL
#define CONFIG_WIFI_AP_CHANNEL          13
#endif

#define WIFI_IFNAME_MAX_SIZE            16
#define WIFI_MAX_KEY_LEN                65
#define WIFI_MAX_SSID_LEN               33

#define TOTAL_AP_SSID                   CONFIG_WIFI_AP_SSID
#define TOTAL_AP_PASSWORD               CONFIG_WIFI_AP_PASSWORD

#ifndef CONFIG_WIFI_INIT_TIMEOUT_MS
#define CONFIG_WIFI_INIT_TIMEOUT_MS     10000
#endif

#define TOTAL_WIFI_LOG                  "[TOTAL_WIFI]"
#define TOTAL_WIFI_INIT_WAIT_DELAY      10
#define TOTAL_WIFI_CHANNEL              CONFIG_WIFI_AP_CHANNEL
#define TOTAL_WIFI_SECURITY_TYPE        3       /* WPA/WPA2 PSK */
#define TOTAL_WIFI_BEACON_INTERVAL      100
#define TOTAL_WIFI_DTIM_PERIOD          2
#define TOTAL_WIFI_GROUP_REKEY          86400
#define TOTAL_WIFI_PROTOCOL_MODE        4       /* 802.11b + g + n + ax */

/* ============================================================================
 * Static State
 * ============================================================================ */
#ifndef CONFIG_WIFI_AP_IP
#define CONFIG_WIFI_AP_IP               "192.168.43.1"
#endif

static bool g_wifi_ready = false;
static const char *g_ap_ip_str = CONFIG_WIFI_AP_IP;

/* ============================================================================
 * Public API
 * ============================================================================ */

bool wifi_main_controller_init(void)
{
    td_char ssid[WIFI_MAX_SSID_LEN] = TOTAL_AP_SSID;
    td_char pre_shared_key[WIFI_MAX_KEY_LEN] = TOTAL_AP_PASSWORD;
    softap_config_stru hapd_conf = {0};
    softap_config_advance_stru config = {0};
    td_char ifname[WIFI_IFNAME_MAX_SIZE + 1] = "ap0";
    struct netif *netif_p = TD_NULL;
    ip4_addr_t st_gw;
    ip4_addr_t st_ipaddr;
    ip4_addr_t st_netmask;

    unsigned int o1 = 192, o2 = 168, o3 = 43, o4 = 1;
    if (sscanf(CONFIG_WIFI_AP_IP, "%u.%u.%u.%u", &o1, &o2, &o3, &o4) != 4 ||
        o1 > 255 || o2 > 255 || o3 > 255 || o4 > 255) {
        o1 = 192; o2 = 168; o3 = 43; o4 = 1;
    }
    IP4_ADDR(&st_ipaddr, (uint8_t)o1, (uint8_t)o2, (uint8_t)o3, (uint8_t)o4);
    IP4_ADDR(&st_netmask, 255, 255, 255, 0);
    IP4_ADDR(&st_gw, (uint8_t)o1, (uint8_t)o2, (uint8_t)o3, (uint8_t)o4);

    /* Wait for WiFi stack to be initialized */
    osal_printk("%s waiting wifi init...\r\n", TOTAL_WIFI_LOG);

    uint32_t waited_ms = 0;
    while (wifi_is_wifi_inited() == 0) {
        (void)osDelay(TOTAL_WIFI_INIT_WAIT_DELAY);
        waited_ms += TOTAL_WIFI_INIT_WAIT_DELAY;

        if (waited_ms >= CONFIG_WIFI_INIT_TIMEOUT_MS) {
            osal_printk("%s wait wifi init timeout after %lu ms\r\n",
                        TOTAL_WIFI_LOG,
                        (unsigned long)waited_ms);

            g_wifi_ready = false;
            sensor_manager_update_wifi_state(WIFI_STATE_ERROR);
            sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
            return false;
        }
    }

    osal_printk("%s wifi init done, waited=%lu ms.\r\n",
                TOTAL_WIFI_LOG,
                (unsigned long)waited_ms);

    memset(&hapd_conf, 0, sizeof(hapd_conf));
    memset(&config, 0, sizeof(config));

    /* Configure SoftAP basic parameters */
    (td_void)memcpy_s(hapd_conf.ssid, sizeof(hapd_conf.ssid), ssid, sizeof(ssid));
    (td_void)memcpy_s(hapd_conf.pre_shared_key, WIFI_MAX_KEY_LEN, pre_shared_key, WIFI_MAX_KEY_LEN);
    hapd_conf.security_type = TOTAL_WIFI_SECURITY_TYPE;
    hapd_conf.channel_num = TOTAL_WIFI_CHANNEL;
    hapd_conf.wifi_psk_type = 0;

    /* Configure SoftAP advance parameters */
    config.beacon_interval = TOTAL_WIFI_BEACON_INTERVAL;
    config.dtim_period = TOTAL_WIFI_DTIM_PERIOD;
    config.gi = 0;
    config.group_rekey = TOTAL_WIFI_GROUP_REKEY;
    config.protocol_mode = TOTAL_WIFI_PROTOCOL_MODE;
    config.hidden_ssid_flag = 1;    /* 1: SSID visible (not hidden) */

    if (wifi_set_softap_config_advance(&config) != 0) {
        osal_printk("%s set softap advance config failed.\r\n", TOTAL_WIFI_LOG);
        g_wifi_ready = false;
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        return false;
    }

    /* Start SoftAP */
    if (wifi_softap_enable(&hapd_conf) != 0) {
        osal_printk("%s softap enable failed.\r\n", TOTAL_WIFI_LOG);
        g_wifi_ready = false;
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        return false;
    }

    /* Find AP network interface */
    netif_p = netif_find(ifname);
    if (netif_p == TD_NULL) {
        osal_printk("%s netif_find ap0 failed.\r\n", TOTAL_WIFI_LOG);
        (td_void)wifi_softap_disable();
        g_wifi_ready = false;
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        return false;
    }

    /* Set AP IP address */
    if (netifapi_netif_set_addr(netif_p, &st_ipaddr, &st_netmask, &st_gw) != 0) {
        osal_printk("%s set addr failed.\r\n", TOTAL_WIFI_LOG);
        (td_void)wifi_softap_disable();
        g_wifi_ready = false;
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        return false;
    }

    /* Start DHCP Server */
    if (netifapi_dhcps_start(netif_p, NULL, 0) != 0) {
        osal_printk("%s dhcps start failed.\r\n", TOTAL_WIFI_LOG);
        (td_void)wifi_softap_disable();
        g_wifi_ready = false;
        sensor_manager_set_fault(FAULT_WIFI_SERVER_ERROR);
        return false;
    }

    g_wifi_ready = true;
    sensor_manager_update_wifi_state(WIFI_STATE_AP_ACTIVE);
    sensor_manager_clear_fault(FAULT_WIFI_DISCONNECTED);
    sensor_manager_clear_fault(FAULT_WIFI_SERVER_ERROR);

    osal_printk("%s softap started. SSID=%s IP=%s\r\n",
                TOTAL_WIFI_LOG,
                TOTAL_AP_SSID,
                g_ap_ip_str);

    return true;
}

bool wifi_is_ready(void)
{
    return g_wifi_ready;
}

const char *wifi_get_ap_ip_str(void)
{
    return g_ap_ip_str;
}
