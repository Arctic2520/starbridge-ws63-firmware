/**
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
 *
 * Description: Camera and IR light trigger output driver.
 *              Uses GPIO bit-bang for pulse generation.
 *              Local test/debug only — no UTC/timebase dependency.
 *              Remote light control is handled by control/remote_light_control.
 */

#ifndef TRIGGER_OUTPUT_H
#define TRIGGER_OUTPUT_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ============================================================================
 * API Functions
 * ============================================================================ */

/**
 * @brief Initialize trigger outputs.
 *        Configures CAM_TRIG (GPIO03/PWM3) and LIGHT_TRIG (GPIO04/PWM4).
 */
void trigger_output_init(void);

/**
 * @brief Fire trigger immediately (for testing/manual override).
 * @param cam_width_us   Camera pulse width in microseconds.
 * @param light_width_us IR light pulse width in microseconds.
 * @param light_delay_us Light delay relative to camera:
 *                       > 0: light fires after camera
 *                       < 0: light fires before camera
 */
void trigger_output_now(uint16_t cam_width_us, uint16_t light_width_us, int32_t light_delay_us);

/**
 * @brief Set default trigger parameters.
 */
void trigger_set_default_params(uint16_t cam_width_us, uint16_t light_width_us,
                                int32_t light_delay_us);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* TRIGGER_OUTPUT_H */
