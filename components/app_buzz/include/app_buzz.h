// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Start the vibration task if haptics are on in Vibe Mode settings (read
 * once; Vibe Mode owns that preference). Call once after nvs_flash_init(). */
esp_err_t app_buzz_start(void);

/** True when haptics are on in Vibe Mode and the motor started. */
bool app_buzz_available(void);

/** Ask for one warning pulse; never blocks, a pulse already running absorbs it. */
void app_buzz_pulse(void);

#ifdef __cplusplus
}
#endif
