// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Sound level, portable: A-weighting, Fast time weighting, peak hold, max,
 * average and a 2-minute history. No I/O; the caller feeds samples and owns
 * locking. Contracts: ../README.md. */

#define APP_LEVEL_FLOOR_DB 20           /**< readings below show as this */
#define APP_LEVEL_CEIL_DB 120           /**< readings above show as this */
#define APP_LEVEL_TICK_MS 100           /**< history resolution */
#define APP_LEVEL_HISTORY_S 120         /**< history length */
#define APP_LEVEL_HISTORY_TICKS (APP_LEVEL_HISTORY_S * 1000 / APP_LEVEL_TICK_MS)
#define APP_LEVEL_COLUMNS 24            /**< history columns of 5 s */
#define APP_LEVEL_TICKS_PER_COLUMN (APP_LEVEL_HISTORY_TICKS / APP_LEVEL_COLUMNS)
#define APP_LEVEL_PEAK_HOLD_MS 2000     /**< the peak dot stays this long */
#define APP_LEVEL_PEAK_FALL_DB_S 20     /**< then falls this fast */

/** A-weighting filter: three biquads designed for one sample rate. */
typedef struct {
    float b[3][3];
    float a[3][2];
    float z[3][2];
} app_level_filter_t;

/** Design the filter for sample_rate (8000..192000 Hz); gain 1 at 1 kHz.
 * Returns false for an unsupported rate. */
bool app_level_filter_init(app_level_filter_t *filter, uint32_t sample_rate);

/** Filter count samples in place (scaled to -1..1) and return the mean square
 * of the result; 0 for count 0. */
float app_level_filter_block(app_level_filter_t *filter, float *samples, size_t count);

/** Meter state; zero it with app_level_meter_init(). */
typedef struct {
    float offset_db;                    /**< dB SPL of a full-scale (1.0 RMS) signal */
    double fast;                        /**< Fast-weighted mean square */
    bool has_level;
    uint32_t tick_ms;                   /**< time inside the current tick */
    float peak_db;
    uint32_t peak_age_ms;
    float max_db;
    double sum_energy;                  /**< since reset, for the average */
    double sum_ms;
    uint8_t history[APP_LEVEL_HISTORY_TICKS];   /**< dB per tick, 0 = none yet */
    uint16_t history_head;              /**< next slot to write */
    uint16_t history_count;
} app_level_meter_t;

/** Start a meter; offset_db converts full-scale RMS to dB SPL (calibration). */
void app_level_meter_init(app_level_meter_t *meter, float offset_db);

/** Add one block: its A-weighted mean square and length in ms (1..1000). */
void app_level_meter_add(app_level_meter_t *meter, float mean_square, uint32_t block_ms);

/** Forget max and average; the level, peak and history go on. */
void app_level_meter_reset(app_level_meter_t *meter);

/** What the screen shows. All dB values are whole dB A, clamped to
 * APP_LEVEL_FLOOR_DB..APP_LEVEL_CEIL_DB. */
typedef struct {
    bool valid;                         /**< false until the first block */
    uint8_t level_db;                   /**< Fast level now */
    uint8_t peak_db;                    /**< held peak */
    uint8_t max_db;                     /**< since reset */
    uint8_t avg_db;                     /**< energy average since reset */
    uint8_t columns[APP_LEVEL_COLUMNS]; /**< loudest level per 5 s, oldest first; 0 = none */
    uint16_t over_s;                    /**< seconds in the history at or above warn_db */
} app_level_reading_t;

/** Summarise the meter for the screen; warn_db selects over_s. */
void app_level_meter_read(const app_level_meter_t *meter, uint8_t warn_db,
                          app_level_reading_t *out);

/** Clamp and round a dB value to the display range. */
uint8_t app_level_round_db(float db);

/** A word for a level ("Quiet", "Conversation", ...); never NULL. */
const char *app_level_word(uint8_t db);

#ifdef __cplusplus
}
#endif
