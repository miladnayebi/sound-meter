// SPDX-License-Identifier: Apache-2.0
/* Private to app_meter: shared by app_meter.c (live page, warning, events),
 * app_meter_history.c (Last 2 min page) and app_meter_settings.c (Settings
 * drawer). Never included outside this component. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_meter.h"
#include "meter_tables.h"

#define COLOR_WHITE 0xFFFFFFu
#define COLOR_ORANGE 0xFF4C00u          /* brand orange, RGB (255, 76, 0) */
#define COLOR_BLACK 0x000000u           /* hidden warning ticks */
#define COLOR_DOT_IDLE 0x282828u        /* scene default for every dot */
#define TEXT_CACHE_LEN 24               /* longest label text plus NUL */

typedef esp_gsp_err_t (*meter_text_fn)(esp_gsp_handle_t, const char *);

/* What a text label currently shows; setters run only when it changes. */
typedef struct {
    char text[TEXT_CACHE_LEN];
    bool valid;
} text_cache_t;

struct app_meter {
    esp_gsp_handle_t ui;
    app_meter_source_t source;
    void *refresh_timer;
    app_meter_reading_t reading;        /* latest, from source.read */
    /* colors shown, like the scene's */
    uint32_t ring[METER_RING_DOTS];
    uint32_t ticks_color[METER_WARN_TICKS];
    uint32_t hist[METER_HIST_ROWS * METER_HIST_COLUMNS];
    /* live page */
    bool hot;                           /* orange warning shown */
    uint32_t last_buzz_tick;
    text_cache_t level_text, level_hot_text, word_text, word_hot_text, stats_text;
    text_cache_t over_text;
    /* settings */
    uint8_t warn_db;
    bool vibrate;
    bool vibrate_allowed;
    bool auto_rotate;
    bool dim_screen;
    text_cache_t warn_text;
    /* diagnostics */
    uint32_t ticks;
    uint32_t buzzes;
    uint32_t resets;
    uint32_t setting_changes;
    esp_gsp_err_t last_error;
};

/* app_meter.c */
void meter_remember_error(struct app_meter *m, esp_gsp_err_t err);
void meter_set_text(struct app_meter *m, text_cache_t *cache, meter_text_fn setter,
                    const char *text);
void meter_set_color(struct app_meter *m, uint32_t *cache, meter_color_fn setter,
                     uint32_t color);
void meter_draw_live(struct app_meter *m);

/* app_meter_history.c */
void meter_draw_history(struct app_meter *m);

/* app_meter_settings.c */
void meter_settings_init(struct app_meter *m);
void meter_settings_warn_step(struct app_meter *m, int direction);
void meter_settings_toggle_vibrate(struct app_meter *m);
void meter_settings_toggle_rotate(struct app_meter *m);
void meter_settings_toggle_dim(struct app_meter *m);
