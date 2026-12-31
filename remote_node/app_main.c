/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: StarBridge WS63 Remote Node (peripheral_LED) Main Application.
 */

#include "pinctrl.h"
#include "gpio.h"
#include "uart.h"
#include "i2c.h"
#include "tcxo.h"
#include "soc_osal.h"
#include "app_init.h"
#include "common_def.h"
#include "errcode.h"
#include "board_bmh63_pins.h"
#include "ina3221.h"
#include "sht40.h"
#include "bmi270_port.h"
#include "sensor_manager.h"
#include "led/led_controller.h"
#include "sle/sle_peripheral_client.h"
#include "sle_packet.h"
#include "wifi/peripheral_wifi.h"
#include "wifi/peripheral_http_server.h"

#ifndef CONFIG_TASK_PRIO_LED_CONTROLLER
#define CONFIG_TASK_PRIO_LED_CONTROLLER        28
#endif
#ifndef CONFIG_TASK_PRIO_SLE_CLIENT
#define CONFIG_TASK_PRIO_SLE_CLIENT            26
#endif
#ifndef CONFIG_TASK_PRIO_REMOTE_STATUS
#define CONFIG_TASK_PRIO_REMOTE_STATUS         23
#endif
#ifndef CONFIG_TASK_PRIO_SENSOR
#define CONFIG_TASK_PRIO_SENSOR                25
#endif
#ifndef CONFIG_TASK_PRIO_PERIPHERAL_HTTP
#define CONFIG_TASK_PRIO_PERIPHERAL_HTTP       24
#endif
#ifndef CONFIG_PERIPHERAL_HTTP_TASK_STACK_SIZE
#define CONFIG_PERIPHERAL_HTTP_TASK_STACK_SIZE 0x4000
#endif
#ifndef CONFIG_TASK_STACK_SIZE
#define CONFIG_TASK_STACK_SIZE                 0x2000
#endif
#ifndef CONFIG_PERIPHERAL_WIFI_AP_ENABLE
#define CONFIG_PERIPHERAL_WIFI_AP_ENABLE       1
#endif

static osal_task *create_task(osal_kthread_handler handler, const char *name,
                              uint32_t priority, uint32_t stack_size)
{
    osal_task *task_handle = osal_kthread_create(handler, 0, name, stack_size);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, priority);
        osal_printk("[APP] Task '%s' created (prio=%lu, stack=0x%lx).\r\n",
                    name, (unsigned long)priority, (unsigned long)stack_size);
    } else {
        osal_printk("[APP] ERROR: Failed to create task '%s'.\r\n", name);
    }
    return task_handle;
}

static void app_log_uart0_init(void)
{
    board_dbg_uart_pinmux();

    osal_printk("\r\n");
    osal_printk("========================================\r\n");
    osal_printk("  StarBridge WS63 - Remote Light Node\r\n");
    osal_printk("  BM-H63 / WS63 Platform (Node %u)\r\n", (unsigned int)NODE_ID_DEFAULT);
    osal_printk("========================================\r\n");
}

static void app_i2c_inner_init(void)
{
    board_i2c_inner_pinmux();

#ifndef CONFIG_I2C_INNER_BAUDRATE
#define CONFIG_I2C_INNER_BAUDRATE 400000
#endif
    uint32_t baudrate = CONFIG_I2C_INNER_BAUDRATE;
    errcode_t ret = uapi_i2c_master_init(I2C_BUS_INNER, baudrate, 0);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[BOARD] Internal I2C init failed ret=%d\r\n", (int)ret);
    } else {
        osal_printk("[BOARD] Internal I2C initialized (I2C1, %lu Hz).\r\n",
                    (unsigned long)baudrate);
    }
}

static void *app_main_entry(const char *arg)
{
    unused(arg);

    board_pins_init_safe_state();
    app_log_uart0_init();

    sensor_manager_init();
    app_i2c_inner_init();

    ina3221_init();
    sht40_init_internal();
    (void)bmi270_port_init();

    led_controller_init();
    sle_peripheral_client_init();

#if CONFIG_PERIPHERAL_WIFI_AP_ENABLE
    (void)peripheral_wifi_init();
#endif

    create_task((osal_kthread_handler)led_controller_task, "LedCtrlTask",
                CONFIG_TASK_PRIO_LED_CONTROLLER, CONFIG_TASK_STACK_SIZE);

    create_task((osal_kthread_handler)sle_client_task, "SleClientTask",
                CONFIG_TASK_PRIO_SLE_CLIENT, CONFIG_TASK_STACK_SIZE);

    create_task((osal_kthread_handler)sensor_manager_task, "SensorTask",
                CONFIG_TASK_PRIO_SENSOR, CONFIG_TASK_STACK_SIZE);

    create_task((osal_kthread_handler)sle_remote_status_task, "RemoteStatusTask",
                CONFIG_TASK_PRIO_REMOTE_STATUS, CONFIG_TASK_STACK_SIZE);

#if CONFIG_PERIPHERAL_WIFI_AP_ENABLE
    create_task((osal_kthread_handler)peripheral_http_server_task, "PeriphHttpTask",
                CONFIG_TASK_PRIO_PERIPHERAL_HTTP, CONFIG_PERIPHERAL_HTTP_TASK_STACK_SIZE);
#endif

    osal_printk("[APP] ========================================\r\n");
    osal_printk("[APP] All tasks started. System running.\r\n");
    osal_printk("[APP] ========================================\r\n");

    return NULL;
}

static void app_main_task_create(void)
{
    osal_kthread_lock();
    osal_task *task_handle = osal_kthread_create(
        (osal_kthread_handler)app_main_entry,
        0,
        "AppMainTask",
        CONFIG_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, 26);
    }
    osal_kthread_unlock();
}

app_run(app_main_task_create);
