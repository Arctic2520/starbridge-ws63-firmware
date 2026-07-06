/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Total Control Main Application.
 *              Main controller entry point with new architecture:
 *              - Sensor collection (no GNSS/timebase dependency)
 *              - SLE status broadcast + connected 1-to-1 remote light command
 *              - WiFi SoftAP + unified HTTP server
 *
 * Hardware: BM-H63 / WS63 module
 * Peripherals: INA3221, SHT40 (x2), BMI270, Camera/IR trigger,
 *              SLE communication, WiFi SoftAP.
 *
 * Boot order (sensor_manager MUST init before drivers to preserve fault flags):
 *   1. board_pins_init_safe_state()
 *   2. board_dbg_uart_pinmux() + log_uart0_init()
 *   3. sensor_manager_init()          ← before any sensor driver sets fault
 *   4. board_i2c_inner_pinmux() + i2c_inner_init()
 *   5. soft_i2c_init()
 *   6. ina3221_init()
 *   7. sht40_init_internal() + sht40_init_external()
 *   8. bmi270_init() (probe only, don't block system)
 *   9. trigger_output_init() (local test only)
 *  10. board_self_test() (if CONFIG_BOARD_SELF_TEST_ENABLE)
 *  11. sle_main_controller_init()
 *  12. sle_remote_cmd_init()
 *  13. wifi_main_controller_init()
 *  14. Create OSAL tasks: Sensor, SLE, HTTP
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
#include "drivers/ina3221.h"
#include "drivers/sht40.h"
#include "drivers/soft_i2c.h"
#include "drivers/bmi270_port.h"
#include "drivers/trigger_output.h"
#include "drivers/sensor_manager.h"
#include "drivers/board_self_test.h"
#include "sle/sle_main_controller.h"
#include "sle/sle_packet.h"
#include "sle/sle_remote_cmd.h"
#include "wifi/wifi_main_controller.h"
#include "wifi/wifi_http_server.h"
#include "uart/ss928_uart.h"
#include "protocol/ss928_protocol.h"
#include "control/measure_sequence.h"
#include "sle/node_registry.h"

/* ============================================================================
 * Task Configuration
 * ============================================================================ */
#ifndef CONFIG_TASK_PRIO_SENSOR
#define CONFIG_TASK_PRIO_SENSOR        25
#endif
#ifndef CONFIG_TASK_PRIO_SLE
#define CONFIG_TASK_PRIO_SLE           26
#endif
#ifndef CONFIG_TASK_PRIO_WIFI_HTTP
#define CONFIG_TASK_PRIO_WIFI_HTTP     24
#endif
#ifndef CONFIG_TASK_STACK_SIZE
#define CONFIG_TASK_STACK_SIZE         0x2000
#endif
#ifndef CONFIG_WIFI_HTTP_TASK_STACK_SIZE
#define CONFIG_WIFI_HTTP_TASK_STACK_SIZE 0x4000
#endif
#ifndef CONFIG_TASK_PRIO_SS928_UART_RX
#define CONFIG_TASK_PRIO_SS928_UART_RX     23
#endif
#ifndef CONFIG_TASK_PRIO_SS928_STATUS
#define CONFIG_TASK_PRIO_SS928_STATUS      27
#endif
#ifndef CONFIG_SS928_UART_RX_TASK_STACK_SIZE
#define CONFIG_SS928_UART_RX_TASK_STACK_SIZE   0x2000
#endif
#ifndef CONFIG_SS928_UART_STATUS_TASK_STACK_SIZE
#define CONFIG_SS928_UART_STATUS_TASK_STACK_SIZE 0x2000
#endif

/* ============================================================================
 * Task Stack Sizes
 * ============================================================================ */
#define SENSOR_TASK_STACK_SIZE         CONFIG_TASK_STACK_SIZE
#define SLE_TASK_STACK_SIZE            CONFIG_TASK_STACK_SIZE
#define WIFI_HTTP_TASK_STACK_SIZE      CONFIG_WIFI_HTTP_TASK_STACK_SIZE
#define SS928_UART_RX_TASK_STACK_SIZE  CONFIG_SS928_UART_RX_TASK_STACK_SIZE
#define SS928_UART_STATUS_TASK_STACK_SIZE CONFIG_SS928_UART_STATUS_TASK_STACK_SIZE

/* ============================================================================
 * Internal Helper: Create OSAL Task
 *
 * NOTE: Does NOT free task_handle after creation.
 *       SDK samples typically keep the handle for the OS to manage.
 *       If SDK sample explicitly calls osal_kfree(task_handle), add it back.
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
    osal_printk("  TOTAL CONTROL - Main Controller\r\n");
    osal_printk("  BM-H63 / WS63 Platform\r\n");
    osal_printk("  Sensor Gateway + WiFi HTTP + SLE 1-to-1\r\n");
    osal_printk("========================================\r\n");
    osal_printk("\r\n[TOTAL_CONTROL] Boot without GNSS.\r\n");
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

    /* Step 1: GPIO safe state */
    board_pins_init_safe_state();

    /* Step 2: Debug UART0 */
    app_log_uart0_init();

    /* Step 3: Sensor manager (MUST be before sensor drivers — preserves fault flags) */
    sensor_manager_init();

    /* Step 4: Internal I2C */
    app_i2c_inner_init();

    /* Step 5: External software I2C */
    soft_i2c_init();

    /* Step 6: INA3221 */
    ina3221_init();

    /* Step 7: SHT40 */
    sht40_init_internal();
    sht40_init_external();

    /* Step 8: BMI270 (probe only) */
    bmi270_port_init();

    /* Step 9: Trigger outputs (local test only — disabled by default) */
#if CONFIG_ENABLE_LEGACY_TRIGGER_OUTPUT
    trigger_output_init();
#endif

    /* Step 10: Board self-test */
#if CONFIG_BOARD_SELF_TEST_ENABLE
    board_self_test();
#endif

    /* Step 11: SLE main controller */
    sle_main_controller_init();

    /* Step 12: SLE remote command */
    sle_remote_cmd_init();

    /* Step 12.5: Node registry */
    node_registry_init();

    /* Step 12.6: Measurement sequence controller */
    measure_sequence_init();

    /* Step 12.7: SS928 UART2 init */
    ss928_uart_init();

    /* Step 13: WiFi SoftAP */
    wifi_main_controller_init();

    /* Step 14: Create OSAL tasks */

    /* Sensor manager task */
    create_task((osal_kthread_handler)sensor_manager_task, "SensorTask",
                CONFIG_TASK_PRIO_SENSOR, SENSOR_TASK_STACK_SIZE);

    /* SLE data send task */
    create_task((osal_kthread_handler)sle_task, "SleTask",
                CONFIG_TASK_PRIO_SLE, SLE_TASK_STACK_SIZE);

    /* Unified WiFi HTTP server task (replaces data + command tasks) */
    create_task((osal_kthread_handler)wifi_http_server_task, "WifiHttpTask",
                CONFIG_TASK_PRIO_WIFI_HTTP, WIFI_HTTP_TASK_STACK_SIZE);

    /* SS928 UART RX task (high priority) */
    create_task((osal_kthread_handler)ss928_uart_rx_task, "Ss928UartRxTask",
                CONFIG_TASK_PRIO_SS928_UART_RX, SS928_UART_RX_TASK_STACK_SIZE);

    /* SS928 status report task */
    create_task((osal_kthread_handler)ss928_uart_status_task, "Ss928StatusTask",
                CONFIG_TASK_PRIO_SS928_STATUS, SS928_UART_STATUS_TASK_STACK_SIZE);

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
        /* NOTE: Do NOT osal_kfree(task_handle) unless SDK sample explicitly does.
         * The OS may manage the handle internally. */
    }
    osal_kthread_unlock();
}

/* Run at boot */
app_run(app_main_task_create);
