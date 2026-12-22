// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "app_level.h"
#include "esp_gsp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque meter controller; ownership and threading contracts: ../README.md. */
typedef struct app_meter *app_meter_handle_t;

#define APP_METER_WARN_MIN_DB 60
#define APP_METER_WARN_MAX_DB 100
#define APP_METER_WARN_STEP_DB 5
#define APP_METER_WARN_DEFAULT_DB 85

/** One reading of the sound source. */
typedef struct {
    bool failed;                        /**< the microphone could not be started */
    app_level_reading_t level;          /**< level.valid is false until the first block */
} app_meter_reading_t;

/** Sound source and settings; every callback runs on the GSP UI loop and must
 * not block. read fills *out for the warning level warn_db. reset starts Max
 * and Avg again. buzz asks for one short warning pulse. vibrate_allowed reports
 * the board-wide haptics preference. The get/set pairs read and change the
 * Warn at, Vibrate, Auto-rotate and Dim screen settings; a set returns true
 * when the source accepted and saved the value. The controller never touches
 * the microphone, motor or display itself. */
typedef struct {
    void (*read)(void *ctx, uint8_t warn_db, app_meter_reading_t *out);
    void (*reset)(void *ctx);
    void (*buzz)(void *ctx);
    uint8_t (*warn_get)(void *ctx);
    bool (*warn_set)(void *ctx, uint8_t warn_db);
    bool (*vibrate_allowed)(void *ctx);
    bool (*vibrate_get)(void *ctx);
    bool (*vibrate_set)(void *ctx, bool enabled);
    bool (*rotate_get)(void *ctx);
    bool (*rotate_set)(void *ctx, bool enabled);
    bool (*dim_get)(void *ctx);
    bool (*dim_set)(void *ctx, bool enabled);
    void *ctx;
} app_meter_source_t;

/** Value copy for diagnostics; no pointers into private controller state. */
typedef struct {
    bool valid;                 /**< a level is shown */
    uint8_t level_db;           /**< level shown */
    bool too_loud;              /**< the orange warning is shown */
    uint8_t warn_db;            /**< Warn at setting */
    bool vibrate;               /**< Vibrate setting */
    uint32_t ticks;             /**< refresh ticks since create */
    uint32_t buzzes;            /**< warning pulses asked for */
    uint32_t resets;            /**< Max/Avg resets */
    uint32_t setting_changes;   /**< settings the source accepted */
    esp_gsp_err_t last_error;   /**< most recent setter/timer error, or ESP_GSP_OK */
} app_meter_snapshot_t;

/** Create a controller drawing into ui and reading from *source (copied).
 * ui, out_handle and every source callback must be non-NULL; ui and
 * source->ctx must outlive the controller. Clears *out_handle on failure. */
esp_gsp_err_t app_meter_create(esp_gsp_handle_t ui, const app_meter_source_t *source,
                               app_meter_handle_t *out_handle);

/** Copy diagnostics; call on the UI loop or after dispatch stops. */
esp_gsp_err_t app_meter_read(app_meter_handle_t handle, app_meter_snapshot_t *out_snapshot);

/** Detach callbacks, stop the timer, release the controller and clear *handle.
 * Quiesce dispatch first and keep the borrowed ui alive. Retains the handle if
 * cleanup fails. */
esp_gsp_err_t app_meter_destroy(app_meter_handle_t *handle);

#ifdef __cplusplus
}
#endif
