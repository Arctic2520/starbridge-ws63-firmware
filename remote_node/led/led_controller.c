/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: LED controller implementation.
 *              Non-blocking FSM: IDLE → WAIT_START_DELAY → BLINK_ON → BLINK_OFF → ...
 *              Uses uapi_tcxo_get_us() for timing, osal_msleep(5) for loop rate.
 */

#include <string.h>
#include "soc_osal.h"
#include "pinctrl.h"
#include "gpio.h"
#include "tcxo.h"
#include "../board_bmh63_pins.h"
#include "led_controller.h"

/* ============================================================================
 * Configuration
 * ============================================================================ */
#ifndef CONFIG_LED_TASK_PERIOD_MS
#define CONFIG_LED_TASK_PERIOD_MS    5
#endif

/* ============================================================================
 * FSM States
 * ============================================================================ */
typedef enum {
    LED_FSM_IDLE = 0,
    LED_FSM_WAIT_START_DELAY,
    LED_FSM_BLINK_ON,
    LED_FSM_BLINK_OFF,
} led_fsm_state_t;

/* ============================================================================
 * Static State
 * ============================================================================ */
static led_fsm_state_t g_fsm_state = LED_FSM_IDLE;
static uint32_t g_cmd_seq = 0;
static uint32_t g_task_hash = 0;
static uint32_t g_period_ms = 0;
static uint16_t g_on_time_ms = 0;
static uint32_t g_duration_ms = 0;
static uint16_t g_start_delay_ms = 0;
static uint32_t g_start_tick_ms = 0;
static uint32_t g_phase_start_tick_ms = 0;
static uint32_t g_cycle_count = 0;
static uint8_t g_led_state = LED_STATE_OFF;

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

static uint32_t get_now_ms(void)
{
    return (uint32_t)(uapi_tcxo_get_us() / 1000ULL);
}

static void led_gpio_set(uint8_t level)
{
    uapi_gpio_set_val(PIN_LED_PDIM, level);
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void led_controller_init(void)
{
    uapi_pin_set_mode(PIN_LED_PDIM, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_LED_PDIM, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_LED_PDIM, GPIO_LEVEL_LOW);

    g_fsm_state = LED_FSM_IDLE;
    g_led_state = LED_STATE_OFF;
    g_cmd_seq = 0;
    g_task_hash = 0;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    g_cycle_count = 0;

    osal_printk("[LED] Controller initialized. GPIO12=LOW (OFF).\r\n");
}

bool led_controller_start_sequence(uint32_t cmd_seq,
                                   uint32_t task_hash,
                                   uint32_t period_ms,
                                   uint16_t on_time_ms,
                                   uint32_t duration_ms,
                                   uint16_t start_delay_ms)
{
    /* Validate parameters */
    if (period_ms == 0) {
        osal_printk("[LED] Invalid period_ms=0\r\n");
        return false;
    }
    if (on_time_ms >= period_ms) {
        osal_printk("[LED] on_time_ms (%u) >= period_ms (%lu)\r\n",
                    on_time_ms, (unsigned long)period_ms);
        return false;
    }
    if (on_time_ms < 10) {
        osal_printk("[LED] on_time_ms (%u) < 10ms, clamping to 10ms\r\n", on_time_ms);
        on_time_ms = 10;
    }

    /* Save parameters */
    g_cmd_seq = cmd_seq;
    g_task_hash = task_hash;
    g_period_ms = period_ms;
    g_on_time_ms = on_time_ms;
    g_duration_ms = duration_ms;
    g_start_delay_ms = start_delay_ms;
    g_cycle_count = 0;

    g_start_tick_ms = get_now_ms();
    g_phase_start_tick_ms = g_start_tick_ms;

    if (start_delay_ms > 0) {
        g_fsm_state = LED_FSM_WAIT_START_DELAY;
        g_led_state = LED_STATE_BLINKING; /* Pending blink */
        osal_printk("[LED] Sequence START: period=%lu on=%u dur=%lu delay=%u → WAIT_START_DELAY\r\n",
                    (unsigned long)period_ms, on_time_ms,
                    (unsigned long)duration_ms, start_delay_ms);
    } else {
        /* Start blinking immediately */
        led_gpio_set(GPIO_LEVEL_HIGH);
        g_fsm_state = LED_FSM_BLINK_ON;
        g_led_state = LED_STATE_BLINKING;
        g_phase_start_tick_ms = g_start_tick_ms;
        osal_printk("[LED] Sequence START: period=%lu on=%u dur=%lu delay=0 → BLINK_ON\r\n",
                    (unsigned long)period_ms, on_time_ms, (unsigned long)duration_ms);
    }

    return true;
}

void led_controller_stop_sequence(void)
{
    osal_printk("[LED] Sequence STOP. Cycles=%lu\r\n", (unsigned long)g_cycle_count);

    led_gpio_set(GPIO_LEVEL_LOW);
    g_fsm_state = LED_FSM_IDLE;
    g_led_state = LED_STATE_OFF;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    g_cycle_count = 0;
}

void led_controller_emergency_off(void)
{
    osal_printk("[LED] EMERGENCY OFF!\r\n");

    led_gpio_set(GPIO_LEVEL_LOW);
    g_fsm_state = LED_FSM_IDLE;
    g_led_state = LED_STATE_OFF;
    g_cmd_seq = 0;
    g_task_hash = 0;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    g_cycle_count = 0;
}

void led_controller_set_manual(bool on)
{
    led_gpio_set(on ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW);
    g_fsm_state = LED_FSM_IDLE;
    g_led_state = on ? LED_STATE_ON : LED_STATE_OFF;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    g_start_delay_ms = 0;
    g_cycle_count = 0;
    osal_printk("[LED] Manual Web override: GPIO12=%s.\r\n", on ? "HIGH" : "LOW");
}

uint8_t led_controller_get_state(void)
{
    return g_led_state;
}

uint32_t led_controller_get_last_cmd_seq(void)
{
    return g_cmd_seq;
}

/* ============================================================================
 * LED Controller Task (non-blocking FSM)
 * ============================================================================ */

void *led_controller_task(const char *arg)
{
    unused(arg);

    osal_printk("[LED] Task started (period=%lums).\r\n",
                (unsigned long)CONFIG_LED_TASK_PERIOD_MS);

    while (1) {
        uint32_t now = get_now_ms();

        switch (g_fsm_state) {
        case LED_FSM_IDLE:
            /* Nothing to do */
            break;

        case LED_FSM_WAIT_START_DELAY: {
            uint32_t elapsed = now - g_start_tick_ms;
            if (elapsed >= g_start_delay_ms) {
                /* Delay expired, transition to BLINK_ON */
                led_gpio_set(GPIO_LEVEL_HIGH);
                g_fsm_state = LED_FSM_BLINK_ON;
                g_phase_start_tick_ms = now;
                osal_printk("[LED] Start delay complete, BLINK_ON.\r\n");
            }
            break;
        }

        case LED_FSM_BLINK_ON: {
            uint32_t phase_elapsed = now - g_phase_start_tick_ms;
            uint32_t total_elapsed = now - g_start_tick_ms;

            /* Check duration expiry */
            if (g_duration_ms > 0 && total_elapsed >= g_duration_ms) {
                osal_printk("[LED] Duration reached. Auto-stop.\r\n");
                led_gpio_set(GPIO_LEVEL_LOW);
                g_fsm_state = LED_FSM_IDLE;
                g_led_state = LED_STATE_OFF;
                break;
            }

            /* Check if ON time has elapsed */
            if (phase_elapsed >= g_on_time_ms) {
                led_gpio_set(GPIO_LEVEL_LOW);
                g_fsm_state = LED_FSM_BLINK_OFF;
                g_phase_start_tick_ms = now;
            }
            break;
        }

        case LED_FSM_BLINK_OFF: {
            uint32_t phase_elapsed = now - g_phase_start_tick_ms;
            uint32_t total_elapsed = now - g_start_tick_ms;

            /* Check duration expiry */
            if (g_duration_ms > 0 && total_elapsed >= g_duration_ms) {
                osal_printk("[LED] Duration reached. Auto-stop.\r\n");
                led_gpio_set(GPIO_LEVEL_LOW);
                g_fsm_state = LED_FSM_IDLE;
                g_led_state = LED_STATE_OFF;
                break;
            }

            /* Check if OFF time has elapsed (period - on_time) */
            uint32_t off_time_ms = g_period_ms - g_on_time_ms;
            if (phase_elapsed >= off_time_ms) {
                led_gpio_set(GPIO_LEVEL_HIGH);
                g_fsm_state = LED_FSM_BLINK_ON;
                g_phase_start_tick_ms = now;
                g_cycle_count++;
            }
            break;
        }
        } /* end switch */

        osal_msleep(CONFIG_LED_TASK_PERIOD_MS);
    }

    return NULL;
}
