// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "app_level.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_MIC_STARTING,   /**< task running, no level yet */
    APP_MIC_RUNNING,    /**< levels arriving */
    APP_MIC_FAILED,     /**< the codec could not be opened or stopped delivering */
} app_mic_state_t;

/** Start the microphone task: ES8311 at 48 kHz, A-weighted, Fast. Call once.
 * On failure no task runs and app_mic_read() reports APP_MIC_FAILED. */
esp_err_t app_mic_start(void);

/** Copy the current reading for warning level warn_db. Any task. */
app_mic_state_t app_mic_read(uint8_t warn_db, app_level_reading_t *out);

/** Start Max and Avg again. Any task. */
void app_mic_reset(void);

#ifdef __cplusplus
}
#endif
