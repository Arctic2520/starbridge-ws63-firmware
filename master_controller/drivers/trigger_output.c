/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Camera and IR light trigger output module.
 *              Uses GPIO bit-bang for pulse generation.
 *              Local test only — no UTC/timebase dependency.
 *              CAM_TRIG: GPIO03 / PWM3
 *              LIGHT_TRIG: GPIO04 / PWM4
 */

#include "pinctrl.h"
#include "gpio.h"
#include "pwm.h"
#include "tcxo.h"
#include "soc_osal.h"
#include "common_def.h"
#include "errcode.h"
#include <string.h>
#include "../board_bmh63_pins.h"
#include "trigger_output.h"

/* ============================================================================
 * Constants
 * ============================================================================ */
#ifndef CONFIG_TRIGGER_CAM_PULSE_WIDTH_US
#define CONFIG_TRIGGER_CAM_PULSE_WIDTH_US   1000
#endif
#ifndef CONFIG_TRIGGER_LIGHT_PULSE_WIDTH_US
#define CONFIG_TRIGGER_LIGHT_PULSE_WIDTH_US 1000
#endif
#ifndef CONFIG_TRIGGER_LIGHT_DELAY_US
#define CONFIG_TRIGGER_LIGHT_DELAY_US       0
#endif

/* ============================================================================
 * Static State
 * ============================================================================ */
static bool g_initialized = false;

static uint16_t g_default_cam_width_us = CONFIG_TRIGGER_CAM_PULSE_WIDTH_US;
static uint16_t g_default_light_width_us = CONFIG_TRIGGER_LIGHT_PULSE_WIDTH_US;
static int32_t g_default_light_delay_us = CONFIG_TRIGGER_LIGHT_DELAY_US;

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

/* Generate a single trigger pulse on one GPIO pin */
static void trigger_gpio_pulse(pin_t pin, uint16_t pulse_width_us)
{
    uapi_gpio_set_val(pin, GPIO_LEVEL_HIGH);
    uapi_tcxo_delay_us(pulse_width_us);
    uapi_gpio_set_val(pin, GPIO_LEVEL_LOW);
}

/* Generate simultaneous trigger pulses on both CAM_TRIG and LIGHT_TRIG.
 * Both pins are raised HIGH together. The shorter pulse ends first,
 * then the longer pulse ends. This ensures true simultaneous rising edges. */
static void trigger_gpio_pulse_both(uint16_t cam_width_us, uint16_t light_width_us)
{
    uint16_t min_w = (cam_width_us < light_width_us) ? cam_width_us : light_width_us;
    uint16_t max_w = (cam_width_us > light_width_us) ? cam_width_us : light_width_us;

    /* Raise both together */
    uapi_gpio_set_val(PIN_CAM_TRIG, GPIO_LEVEL_HIGH);
    uapi_gpio_set_val(PIN_LIGHT_TRIG, GPIO_LEVEL_HIGH);

    /* Wait the shorter pulse width, then drop that pin */
    uapi_tcxo_delay_us(min_w);

    if (cam_width_us == min_w) {
        uapi_gpio_set_val(PIN_CAM_TRIG, GPIO_LEVEL_LOW);
    }
    if (light_width_us == min_w) {
        uapi_gpio_set_val(PIN_LIGHT_TRIG, GPIO_LEVEL_LOW);
    }

    /* Wait remaining time for the longer pulse, then drop it */
    if (max_w > min_w) {
        uapi_tcxo_delay_us(max_w - min_w);
    }

    /* Ensure both are low (redundant for safety) */
    uapi_gpio_set_val(PIN_CAM_TRIG, GPIO_LEVEL_LOW);
    uapi_gpio_set_val(PIN_LIGHT_TRIG, GPIO_LEVEL_LOW);
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void trigger_output_init(void)
{
    /* Initialize PWM subsystem */
    uapi_pwm_init();

    /* Ensure pins start low (already set in safe state init, but re-confirm) */
    uapi_pin_set_mode(PIN_CAM_TRIG, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_CAM_TRIG, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_CAM_TRIG, GPIO_LEVEL_LOW);

    uapi_pin_set_mode(PIN_LIGHT_TRIG, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(PIN_LIGHT_TRIG, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(PIN_LIGHT_TRIG, GPIO_LEVEL_LOW);

    g_initialized = true;
    osal_printk("[TRIGGER] Output initialized (GPIO bit-bang, local test only).\r\n");
    osal_printk("[TRIGGER] Default: CAM=%uus, LIGHT=%uus, LIGHT_DELAY=%dus\r\n",
                g_default_cam_width_us, g_default_light_width_us,
                (int)g_default_light_delay_us);
}

void trigger_output_now(uint16_t cam_width_us, uint16_t light_width_us, int32_t light_delay_us)
{
    if (!g_initialized) return;

    if (light_delay_us == 0) {
        /* Simultaneous: both rising edges at the same time */
        trigger_gpio_pulse_both(cam_width_us, light_width_us);
    } else if (light_delay_us > 0) {
        /* Camera first, then light after delay.
         * NOTE: Current software implementation is NOT precise for non-zero delay.
         * For us-accurate staggered triggering, use hardware timer/PWM compare. */
        trigger_gpio_pulse(PIN_CAM_TRIG, cam_width_us);
        if (light_delay_us > (int32_t)cam_width_us) {
            uapi_tcxo_delay_us((uint32_t)(light_delay_us - (int32_t)cam_width_us));
        }
        trigger_gpio_pulse(PIN_LIGHT_TRIG, light_width_us);
    } else {
        /* light_delay_us < 0: Light first, then camera */
        trigger_gpio_pulse(PIN_LIGHT_TRIG, light_width_us);
        int32_t cam_delay = -light_delay_us;
        if (cam_delay > (int32_t)light_width_us) {
            uapi_tcxo_delay_us((uint32_t)(cam_delay - (int32_t)light_width_us));
        }
        trigger_gpio_pulse(PIN_CAM_TRIG, cam_width_us);
    }
}

void trigger_set_default_params(uint16_t cam_width_us, uint16_t light_width_us,
                                int32_t light_delay_us)
{
    g_default_cam_width_us = cam_width_us;
    g_default_light_width_us = light_width_us;
    g_default_light_delay_us = light_delay_us;
}
