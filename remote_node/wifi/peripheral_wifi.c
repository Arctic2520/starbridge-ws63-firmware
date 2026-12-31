/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: SoftAP initialization for StarBridge WS63 remote node local diagnostics.
 */

#include <string.h>
#include "soc_osal.h"
#include "common_def.h"
#include "cmsis_os2.h"
#include "lwip/netifapi.h"
#include "wifi_hotspot.h"
#include "wifi_hotspot_config.h"
#include "td_base.h"
#include "peripheral_wifi.h"
#include "sensor_manager.h"

#ifndef CONFIG_PERIPHERAL_WIFI_AP_SSID
#define CONFIG_PERIPHERAL_WIFI_AP_SSID       "PeripheralLED"
#endif
#ifndef CONFIG_PERIPHERAL_WIFI_AP_PASSWORD
#define CONFIG_PERIPHERAL_WIFI_AP_PASSWORD   "12345678"
#endif
#ifndef CONFIG_PERIPHERAL_WIFI_AP_CHANNEL
#define CONFIG_PERIPHERAL_WIFI_AP_CHANNEL    6
#endif
#ifndef CONFIG_WIFI_INIT_TIMEOUT_MS
#define CONFIG_WIFI_INIT_TIMEOUT_MS          10000
#endif

#define WIFI_IFNAME_MAX_SIZE     16
#define WIFI_MAX_KEY_LEN         65
#define WIFI_MAX_SSID_LEN        33

static bool g_wifi_ready;
static const char *g_ap_ip = "192.168.44.1";

bool peripheral_wifi_init(void)
{
    td_char ssid[WIFI_MAX_SSID_LEN] = CONFIG_PERIPHERAL_WIFI_AP_SSID;
    td_char key[WIFI_MAX_KEY_LEN] = CONFIG_PERIPHERAL_WIFI_AP_PASSWORD;
    softap_config_stru ap = {0};
    softap_config_advance_stru advance = {0};
    td_char ifname[WIFI_IFNAME_MAX_SIZE + 1] = "ap0";
    struct netif *netif_p;
    ip4_addr_t ip;
    ip4_addr_t mask;
    ip4_addr_t gateway;
    uint32_t waited_ms = 0;

    g_wifi_ready = false;
    sensor_manager_update_wifi_state(WIFI_STATE_OFF);

    while (wifi_is_wifi_inited() == 0) {
        (void)osDelay(10);
        waited_ms += 10;
        if (waited_ms >= CONFIG_WIFI_INIT_TIMEOUT_MS) {
            osal_printk("[PERIPH_WIFI] Wi-Fi init timeout.\r\n");
            sensor_manager_update_wifi_state(WIFI_STATE_ERROR);
            return false;
        }
    }

    (void)memcpy_s(ap.ssid, sizeof(ap.ssid), ssid, sizeof(ssid));
    (void)memcpy_s(ap.pre_shared_key, sizeof(ap.pre_shared_key), key, sizeof(key));
    ap.security_type = 3;
    ap.channel_num = CONFIG_PERIPHERAL_WIFI_AP_CHANNEL;
    ap.wifi_psk_type = 0;

    advance.beacon_interval = 100;
    advance.dtim_period = 2;
    advance.gi = 0;
    advance.group_rekey = 86400;
    advance.protocol_mode = 4;
    advance.hidden_ssid_flag = 1;

    if (wifi_set_softap_config_advance(&advance) != 0 || wifi_softap_enable(&ap) != 0) {
        osal_printk("[PERIPH_WIFI] SoftAP start failed.\r\n");
        sensor_manager_update_wifi_state(WIFI_STATE_ERROR);
        return false;
    }

    netif_p = netif_find(ifname);
    if (netif_p == NULL) {
        osal_printk("[PERIPH_WIFI] ap0 not found.\r\n");
        (void)wifi_softap_disable();
        sensor_manager_update_wifi_state(WIFI_STATE_ERROR);
        return false;
    }

    IP4_ADDR(&ip, 192, 168, 44, 1);
    IP4_ADDR(&mask, 255, 255, 255, 0);
    IP4_ADDR(&gateway, 192, 168, 44, 1);
    if (netifapi_netif_set_addr(netif_p, &ip, &mask, &gateway) != 0 ||
        netifapi_dhcps_start(netif_p, NULL, 0) != 0) {
        osal_printk("[PERIPH_WIFI] IP/DHCP setup failed.\r\n");
        (void)wifi_softap_disable();
        sensor_manager_update_wifi_state(WIFI_STATE_ERROR);
        return false;
    }

    g_wifi_ready = true;
    sensor_manager_update_wifi_state(WIFI_STATE_AP_ACTIVE);
    osal_printk("[PERIPH_WIFI] AP ready. SSID=%s IP=%s\r\n",
                CONFIG_PERIPHERAL_WIFI_AP_SSID, g_ap_ip);
    return true;
}

bool peripheral_wifi_is_ready(void)
{
    return g_wifi_ready;
}

const char *peripheral_wifi_get_ip(void)
{
    return g_ap_ip;
}
