/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Peripheral LED Receiver Application.
 *              Receives LED sequence commands from total_control via SLE,
 *              controls GPIO12 for IR LED blinking (non-blocking),
 *              reads sensors and reports status periodically.
 *
 * Hardware: BM-H63 / WS63 module
 * Peripherals: INA3221, SHT40, BMI270, TPS92512 PDIM LED,
 *              BQ24650 charger monitor, SLE client.
 *
 * Boot order:
 *   1. board_pins_init_safe_state()
 *   2. board_dbg_uart_pinmux() + log_uart0_init()
 *   3. board_i2c_inner_pinmux() + I2C init
 *   4. ina3221_init()
 *   5. sht40_init_internal()
 *   6. bmi270_port_init()
 *   7. led_controller_init()
 *   8. sle_peripheral_client_init()
 *   9. Create OSAL tasks: LedControllerTask, SleClientTask, RemoteStatusTask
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
#include "drivers/ina3221.h"
#include "drivers/sht40.h"
#include "drivers/bmi270_port.h"
#include "drivers/sensor_manager.h"
#include "led/led_controller.h"
#include "sle/sle_peripheral_client.h"
#include "sle/sle_packet.h"
#include "wifi/peripheral_wifi.h"
#include "wifi/peripheral_http_server.h"

/* ============================================================================
 * Task Configuration
 * ============================================================================ */
#ifndef CONFIG_TASK_PRIO_LED_CONTROLLER
#define CONFIG_TASK_PRIO_LED_CONTROLLER   28
#endif
#ifndef CONFIG_TASK_PRIO_SLE_CLIENT
#define CONFIG_TASK_PRIO_SLE_CLIENT       26
#endif
#ifndef CONFIG_TASK_PRIO_REMOTE_STATUS
#define CONFIG_TASK_PRIO_REMOTE_STATUS    23
#endif
#ifndef CONFIG_TASK_PRIO_SENSOR
#define CONFIG_TASK_PRIO_SENSOR           25
#endif
#ifndef CONFIG_TASK_PRIO_PERIPHERAL_HTTP
#define CONFIG_TASK_PRIO_PERIPHERAL_HTTP  24
#endif
#ifndef CONFIG_PERIPHERAL_HTTP_TASK_STACK_SIZE
#define CONFIG_PERIPHERAL_HTTP_TASK_STACK_SIZE 0x4000
#endif
#ifndef CONFIG_TASK_STACK_SIZE
#define CONFIG_TASK_STACK_SIZE            0x2000
#endif

/* ============================================================================
 * Task Stack Sizes
 * ============================================================================ */
#define LED_CONTROLLER_TASK_STACK_SIZE    CONFIG_TASK_STACK_SIZE
#define SLE_CLIENT_TASK_STACK_SIZE        CONFIG_TASK_STACK_SIZE
#define REMOTE_STATUS_TASK_STACK_SIZE     CONFIG_TASK_STACK_SIZE
#define SENSOR_TASK_STACK_SIZE            CONFIG_TASK_STACK_SIZE
#define PERIPHERAL_HTTP_TASK_STACK_SIZE   CONFIG_PERIPHERAL_HTTP_TASK_STACK_SIZE

/* ============================================================================
 * Internal Helper: Create OSAL Task
 * ============================================================================ */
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

/* ============================================================================
 * Initialization Functions
 * ============================================================================ */

static void app_log_uart0_init(void)
{
    board_dbg_uart_pinmux();

    osal_printk("\r\n");
    osal_printk("========================================\r\n");
    osal_printk("  PERIPHERAL LED - Receiver Node\r\n");
    osal_printk("  BM-H63 / WS63 Platform\r\n");
    osal_printk("  SLE Client + LED Controller + Sensors\r\n");
    osal_printk("========================================\r\n");
    osal_printk("\r\n[PERIPHERAL_LED] Node ID = %u\r\n", NODE_ID_DEFAULT);
}

static void app_i2c_inner_init(void)
{
    board_i2c_inner_pinmux();

#ifndef CONFIG_I2C_INNER_BAUDRATE
#define CONFIG_I2C_INNER_BAUDRATE 400000
#endif
    uint32_t baudrate = CONFIG_I2C_INNER_BAUDRATE;
    uint8_t hscode = 0;

    errcode_t ret = uapi_i2c_master_init(I2C_BUS_INNER, baudrate, hscode);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[BOARD] Internal I2C init failed ret=%d\r\n", (int)ret);
    } else {
        osal_printk("[BOARD] Internal I2C initialized (I2C1, %lu Hz).\r\n",
                    (unsigned long)baudrate);
    }
}

/* ============================================================================
 * Main Initialization Sequence
 * ============================================================================ */

static void *app_main_entry(const char *arg)
{
    unused(arg);

    /* Step 1: GPIO safe state (LED OFF, CHG allow) */
    board_pins_init_safe_state();

    /* Step 2: Debug UART0 */
    app_log_uart0_init();

    /* Step 3: Sensor manager (MUST init before drivers to preserve fault flags) */
    sensor_manager_init();

    /* Step 4: Internal I2C */
    app_i2c_inner_init();

    /* Step 5: INA3221 */
    ina3221_init();

    /* Step 5: SHT40 (internal only, no external sensor on this board) */
    sht40_init_internal();

    /* Step 6: BMI270 (probe only, don't block) */
    bmi270_port_init();

    /* Step 7: LED controller */
    led_controller_init();

    /* Step 8: SLE peripheral client */
    sle_peripheral_client_init();

    /* Step 8.5: Wi-Fi SoftAP for local Web diagnostics */
    (void)peripheral_wifi_init();

    /* Step 9: Create OSAL tasks */

    /* LED controller task (highest priority — ensures accurate blink timing) */
    create_task((osal_kthread_handler)led_controller_task, "LedCtrlTask",
                CONFIG_TASK_PRIO_LED_CONTROLLER, LED_CONTROLLER_TASK_STACK_SIZE);

    /* SLE client task (high priority — ensures STOP commands are received promptly) */
    create_task((osal_kthread_handler)sle_client_task, "SleClientTask",
                CONFIG_TASK_PRIO_SLE_CLIENT, SLE_CLIENT_TASK_STACK_SIZE);

    /* Sensor manager task (medium priority — reads INA3221, SHT40, BMI270, charger) */
    create_task((osal_kthread_handler)sensor_manager_task, "SensorTask",
                CONFIG_TASK_PRIO_SENSOR, SENSOR_TASK_STACK_SIZE);

    /* Remote status sender task (lower priority — periodic telemetry) */
    create_task((osal_kthread_handler)sle_remote_status_task, "RemoteStatusTask",
                CONFIG_TASK_PRIO_REMOTE_STATUS, REMOTE_STATUS_TASK_STACK_SIZE);

    /* Local Web diagnostics and manual IR LED control */
    create_task((osal_kthread_handler)peripheral_http_server_task, "PeriphHttpTask",
                CONFIG_TASK_PRIO_PERIPHERAL_HTTP, PERIPHERAL_HTTP_TASK_STACK_SIZE);

    osal_printk("[APP] ========================================\r\n");
    osal_printk("[APP] All tasks started. System running.\r\n");
    osal_printk("[APP] ========================================\r\n");

    return NULL;
}

/* ============================================================================
 * Entry Point
 * ============================================================================ */

static void app_main_task_create(void)
{
    osal_task *task_handle = NULL;
    osal_kthread_lock();
    task_handle = osal_kthread_create(
        (osal_kthread_handler)app_main_entry,
        0,
        "AppMainTask",
        CONFIG_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, 26);
    }
    osal_kthread_unlock();
}

/* Run at boot */
app_run(app_main_task_create);
