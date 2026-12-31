/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Thread-safe, zero-cumulative-drift infrared LED controller.
 *              - Mutex-guarded state shared across LedCtrlTask, SLE notify callback,
 *                and local Web debug HTTP task.
 *              - Phase-locked modular timing `(now - blink_epoch_ms) % period_ms`
 *                prevents scheduling jitter from accumulating across blink cycles.
 */

#include <string.h>
#include "soc_osal.h"
#include "osal_mutex.h"
#include "pinctrl.h"
#include "gpio.h"
#include "tcxo.h"
#include "board_bmh63_pins.h"
#include "led_controller.h"

#ifndef CONFIG_LED_TASK_PERIOD_MS
#define CONFIG_LED_TASK_PERIOD_MS    5
#endif

typedef enum {
    LED_FSM_IDLE = 0,
    LED_FSM_WAIT_START_DELAY,
    LED_FSM_BLINK_ACTIVE,
} led_fsm_state_t;

static osal_mutex g_led_mutex;
static bool g_led_mutex_ready = false;

static led_fsm_state_t g_fsm_state = LED_FSM_IDLE;
static uint32_t g_cmd_seq = 0;
static uint32_t g_task_hash = 0;
static uint32_t g_period_ms = 0;
static uint16_t g_on_time_ms = 0;
static uint32_t g_duration_ms = 0;
static uint16_t g_start_delay_ms = 0;
static uint32_t g_start_tick_ms = 0;
static uint32_t g_blink_epoch_ms = 0;
static uint8_t g_led_state = LED_STATE_OFF;
static bool g_gpio_is_high = false;

static void led_lock(void)
{
    if (g_led_mutex_ready) {
        (void)osal_mutex_lock(&g_led_mutex);
    }
}

static void led_unlock(void)
{
    if (g_led_mutex_ready) {
        osal_mutex_unlock(&g_led_mutex);
    }
}

static uint32_t get_now_ms(void)
{
    return (uint32_t)(uapi_tcxo_get_us() / 1000ULL);
}

static void led_gpio_drive_locked(bool high)
{
    uapi_gpio_set_val(PIN_LED_PDIM, high ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW);
    g_gpio_is_high = high;
}

void led_controller_init(void)
{
    if (!g_led_mutex_ready && osal_mutex_init(&g_led_mutex) == OSAL_SUCCESS) {
        g_led_mutex_ready = true;
    }

    uapi_pin_set_mode(PIN_LED_PDIM, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_LED_PDIM, GPIO_DIRECTION_OUTPUT);

    led_lock();
    led_gpio_drive_locked(false);
    g_fsm_state = LED_FSM_IDLE;
    g_led_state = LED_STATE_OFF;
    g_cmd_seq = 0;
    g_task_hash = 0;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    led_unlock();

    osal_printk("[LED] Controller initialized. GPIO%d=LOW (OFF).\r\n", (int)PIN_LED_PDIM);
}

bool led_controller_start_sequence(uint32_t cmd_seq,
                                   uint32_t task_hash,
                                   uint32_t period_ms,
                                   uint16_t on_time_ms,
                                   uint32_t duration_ms,
                                   uint16_t start_delay_ms)
{
    if (period_ms == 0 || on_time_ms >= period_ms) {
        osal_printk("[LED] Invalid timing: period=%lu on=%u\r\n",
                    (unsigned long)period_ms, on_time_ms);
        return false;
    }
    if (on_time_ms < 10U) {
        on_time_ms = 10U;
    }

    uint32_t now = get_now_ms();

    led_lock();
    g_cmd_seq = cmd_seq;
    g_task_hash = task_hash;
    g_period_ms = period_ms;
    g_on_time_ms = on_time_ms;
    g_duration_ms = duration_ms;
    g_start_delay_ms = start_delay_ms;
    g_start_tick_ms = now;
    g_blink_epoch_ms = now + start_delay_ms;
    g_led_state = LED_STATE_BLINKING;

    if (start_delay_ms > 0) {
        led_gpio_drive_locked(false);
        g_fsm_state = LED_FSM_WAIT_START_DELAY;
    } else {
        led_gpio_drive_locked(true);
        g_fsm_state = LED_FSM_BLINK_ACTIVE;
    }
    led_unlock();

    osal_printk("[LED] Sequence START: period=%lu on=%u dur=%lu delay=%u\r\n",
                (unsigned long)period_ms, on_time_ms,
                (unsigned long)duration_ms, start_delay_ms);
    return true;
}

void led_controller_stop_sequence(void)
{
    led_lock();
    led_gpio_drive_locked(false);
    g_fsm_state = LED_FSM_IDLE;
    g_led_state = LED_STATE_OFF;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    led_unlock();

    osal_printk("[LED] Sequence STOP -> OFF.\r\n");
}

void led_controller_emergency_off(void)
{
    led_lock();
    led_gpio_drive_locked(false);
    g_fsm_state = LED_FSM_IDLE;
    g_led_state = LED_STATE_OFF;
    g_cmd_seq = 0;
    g_task_hash = 0;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    led_unlock();

    osal_printk("[LED] EMERGENCY OFF!\r\n");
}

void led_controller_set_manual(bool on)
{
    led_lock();
    led_gpio_drive_locked(on);
    g_fsm_state = LED_FSM_IDLE;
    g_led_state = on ? LED_STATE_ON : LED_STATE_OFF;
    g_period_ms = 0;
    g_on_time_ms = 0;
    g_duration_ms = 0;
    g_start_delay_ms = 0;
    led_unlock();

    osal_printk("[LED] Manual Web override: GPIO%d=%s.\r\n",
                (int)PIN_LED_PDIM, on ? "HIGH" : "LOW");
}

uint8_t led_controller_get_state(void)
{
    led_lock();
    uint8_t st = g_led_state;
    led_unlock();
    return st;
}

uint32_t led_controller_get_last_cmd_seq(void)
{
    led_lock();
    uint32_t seq = g_cmd_seq;
    led_unlock();
    return seq;
}

void *led_controller_task(const char *arg)
{
    unused(arg);

    osal_printk("[LED] Task started (loop=%lums).\r\n",
                (unsigned long)CONFIG_LED_TASK_PERIOD_MS);

    while (1) {
        uint32_t now = get_now_ms();
        bool auto_stopped = false;

        led_lock();
        if (g_fsm_state == LED_FSM_WAIT_START_DELAY) {
            if ((now - g_start_tick_ms) >= g_start_delay_ms) {
                g_blink_epoch_ms = g_start_tick_ms + g_start_delay_ms;
                g_fsm_state = LED_FSM_BLINK_ACTIVE;
                led_gpio_drive_locked(true);
            }
        }

        if (g_fsm_state == LED_FSM_BLINK_ACTIVE) {
            uint32_t total_elapsed = now - g_start_tick_ms;
            if (g_duration_ms > 0 && total_elapsed >= g_duration_ms) {
                led_gpio_drive_locked(false);
                g_fsm_state = LED_FSM_IDLE;
                g_led_state = LED_STATE_OFF;
                auto_stopped = true;
            } else if (g_period_ms > 0) {
                /* Phase-locked modular position prevents cumulative scheduling drift */
                uint32_t blink_elapsed = now - g_blink_epoch_ms;
                uint32_t pos_in_cycle = blink_elapsed % g_period_ms;
                bool want_high = (pos_in_cycle < g_on_time_ms);
                if (want_high != g_gpio_is_high) {
                    led_gpio_drive_locked(want_high);
                }
            }
        }
        led_unlock();

        if (auto_stopped) {
            osal_printk("[LED] Duration reached. Auto-stop.\r\n");
        }

        osal_msleep(CONFIG_LED_TASK_PERIOD_MS);
    }

    return NULL;
}
