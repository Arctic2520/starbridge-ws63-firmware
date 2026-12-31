/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: StarBridge WS63 Master Controller Main Application.
 */

#include "pinctrl.h"
#include "gpio.h"
#include "uart.h"
#include "i2c.h"
#include "pwm.h"
#include "tcxo.h"
#include "soc_osal.h"
#include "app_init.h"
#include "common_def.h"
#include "errcode.h"
#include "board_bmh63_pins.h"
#include "ina3221.h"
#include "sht40.h"
#include "soft_i2c.h"
#include "bmi270_port.h"
#include "drivers/trigger_output.h"
#include "sensor_manager.h"
#include "drivers/board_self_test.h"
#include "sle/sle_main_controller.h"
#include "sle_packet.h"
#include "sle/sle_remote_cmd.h"
#include "wifi/wifi_main_controller.h"
#include "wifi/wifi_http_server.h"
#include "uart/ss928_uart.h"
#include "protocol/ss928_protocol.h"
#include "control/measure_sequence.h"
#include "sle/node_registry.h"

#ifndef CONFIG_TASK_PRIO_SENSOR
#define CONFIG_TASK_PRIO_SENSOR                  25
#endif
#ifndef CONFIG_TASK_PRIO_SLE
#define CONFIG_TASK_PRIO_SLE                     26
#endif
#ifndef CONFIG_TASK_PRIO_WIFI_HTTP
#define CONFIG_TASK_PRIO_WIFI_HTTP               24
#endif
#ifndef CONFIG_TASK_STACK_SIZE
#define CONFIG_TASK_STACK_SIZE                   0x2000
#endif
#ifndef CONFIG_WIFI_HTTP_TASK_STACK_SIZE
#define CONFIG_WIFI_HTTP_TASK_STACK_SIZE         0x4000
#endif
#ifndef CONFIG_TASK_PRIO_SS928_UART_RX
#define CONFIG_TASK_PRIO_SS928_UART_RX           23
#endif
#ifndef CONFIG_TASK_PRIO_SS928_STATUS
#define CONFIG_TASK_PRIO_SS928_STATUS            27
#endif
#ifndef CONFIG_SS928_UART_RX_TASK_STACK_SIZE
#define CONFIG_SS928_UART_RX_TASK_STACK_SIZE     0x2000
#endif
#ifndef CONFIG_SS928_UART_STATUS_TASK_STACK_SIZE
#define CONFIG_SS928_UART_STATUS_TASK_STACK_SIZE 0x2000
#endif
#ifndef CONFIG_SS928_UART_ENABLE
#define CONFIG_SS928_UART_ENABLE                 1
#endif
#ifndef CONFIG_WIFI_AP_ENABLE
#define CONFIG_WIFI_AP_ENABLE                    1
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
    osal_printk("  StarBridge WS63 - Master Controller\r\n");
    osal_printk("  BM-H63 / WS63 Platform\r\n");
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

    /* Sensor manager MUST initialize before drivers so fault flags are preserved */
    sensor_manager_init();

    app_i2c_inner_init();
    soft_i2c_init();

    ina3221_init();
    sht40_init_internal();
    sht40_init_external();
    (void)bmi270_port_init();

#if defined(CONFIG_ENABLE_LEGACY_TRIGGER_OUTPUT) && CONFIG_ENABLE_LEGACY_TRIGGER_OUTPUT
    trigger_output_init();
#endif

#if defined(CONFIG_BOARD_SELF_TEST_ENABLE) && CONFIG_BOARD_SELF_TEST_ENABLE
    board_self_test();
#endif

    sle_main_controller_init();
    sle_remote_cmd_init();
    node_registry_init();
    measure_sequence_init();

#if CONFIG_SS928_UART_ENABLE
    ss928_uart_init();
#endif

#if CONFIG_WIFI_AP_ENABLE
    (void)wifi_main_controller_init();
#endif

    create_task((osal_kthread_handler)sensor_manager_task, "SensorTask",
                CONFIG_TASK_PRIO_SENSOR, CONFIG_TASK_STACK_SIZE);

    create_task((osal_kthread_handler)sle_task, "SleTask",
                CONFIG_TASK_PRIO_SLE, CONFIG_TASK_STACK_SIZE);

#if CONFIG_WIFI_AP_ENABLE
    create_task((osal_kthread_handler)wifi_http_server_task, "WifiHttpTask",
                CONFIG_TASK_PRIO_WIFI_HTTP, CONFIG_WIFI_HTTP_TASK_STACK_SIZE);
#endif

#if CONFIG_SS928_UART_ENABLE
    create_task((osal_kthread_handler)ss928_uart_rx_task, "Ss928UartRxTask",
                CONFIG_TASK_PRIO_SS928_UART_RX, CONFIG_SS928_UART_RX_TASK_STACK_SIZE);

    create_task((osal_kthread_handler)ss928_uart_status_task, "Ss928StatusTask",
                CONFIG_TASK_PRIO_SS928_STATUS, CONFIG_SS928_UART_STATUS_TASK_STACK_SIZE);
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
