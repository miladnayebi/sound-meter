// SPDX-License-Identifier: Apache-2.0
/* The live page (ring, level, word, Max/Avg), the too-loud warning and the
 * controller lifecycle. Runs only on the GSP UI loop. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_meter_priv.h"

#define REFRESH_PERIOD_MS 100           /* = APP_LEVEL_TICK_MS: one reading per tick */
#define HISTORY_EVERY_TICKS 10          /* redraw Last 2 min once a second */
#define WARN_HYSTERESIS_DB 2            /* stay orange until this far below Warn at */
#define BUZZ_REPEAT_TICKS 50            /* while too loud, buzz again every 5 s */

/* --- helpers shared with the other files --------------------------------- */

void meter_remember_error(struct app_meter *m, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) {
        m->last_error = err;
    }
}

void meter_set_text(struct app_meter *m, text_cache_t *cache, meter_text_fn setter,
                    const char *text)
{
    if (cache && cache->valid && strncmp(cache->text, text, sizeof(cache->text)) == 0) {
        return;
    }
    const esp_gsp_err_t err = setter(m->ui, text);
    meter_remember_error(m, err);
    if (cache) {
        cache->valid = err == ESP_GSP_OK;
        snprintf(cache->text, sizeof(cache->text), "%s", text);
    }
}

void meter_set_color(struct app_meter *m, uint32_t *cache, meter_color_fn setter,
                     uint32_t color)
{
    if (*cache == color) {
        return;
    }
    const esp_gsp_err_t err = setter(m->ui, color);
    meter_remember_error(m, err);
    if (err == ESP_GSP_OK) {
        *cache = color;
    }
}

/* --- live page ----------------------------------------------------------- */

/* Ring dot nearest to a level, or -1 below the scale. */
static int ring_index(uint8_t db)
{
    if (db < METER_RING_LO_DB) {
        return -1;
    }
    const int span = METER_RING_HI_DB - METER_RING_LO_DB;
    const int k = ((db - METER_RING_LO_DB) * (METER_RING_DOTS - 1) * 2 + span) / (2 * span);
    return k < METER_RING_DOTS ? k : METER_RING_DOTS - 1;
}

static void draw_ring(struct app_meter *m, const app_level_reading_t *r)
{
    const int level = r->valid ? ring_index(r->level_db) : -1;
    const int peak = r->valid ? ring_index(r->peak_db) : -1;
    const int warn = ring_index(m->warn_db);
    for (int k = 0; k < METER_RING_DOTS; ++k) {
        const bool lit = k <= level || k == peak;
        const uint32_t color = !lit ? COLOR_DOT_IDLE : k >= warn ? COLOR_ORANGE : COLOR_WHITE;
        meter_set_color(m, &m->ring[k], RING_SET[k], color);
    }
    const int tick = (m->warn_db - METER_WARN_LO_DB) / METER_WARN_STEP_DB;
    for (int k = 0; k < METER_WARN_TICKS; ++k) {
        meter_set_color(m, &m->ticks_color[k], WARN_SET[k], k == tick ? COLOR_ORANGE : COLOR_BLACK);
    }
}

static void show_hot(struct app_meter *m, bool hot)
{
    if (hot == m->hot) {
        return;
    }
    meter_remember_error(m, gsp_meter_level_box_set_visible(m->ui, !hot));
    meter_remember_error(m, gsp_meter_level_hot_box_set_visible(m->ui, hot));
    meter_remember_error(m, gsp_meter_word_box_set_visible(m->ui, !hot));
    meter_remember_error(m, gsp_meter_word_hot_box_set_visible(m->ui, hot));
    m->hot = hot;
}

void meter_draw_live(struct app_meter *m)
{
    const app_level_reading_t *r = &m->reading.level;
    draw_ring(m, r);
    char level[TEXT_CACHE_LEN];
    char stats[TEXT_CACHE_LEN];
    const char *word;
    if (r->valid) {
        snprintf(level, sizeof(level), "%u", (unsigned)r->level_db);
        snprintf(stats, sizeof(stats), "Max %u  Avg %u", (unsigned)r->max_db,
                 (unsigned)r->avg_db);
        word = m->hot ? "Too loud" : app_level_word(r->level_db);
    } else {
        snprintf(level, sizeof(level), "--");
        snprintf(stats, sizeof(stats), " ");
        word = m->reading.failed ? "No microphone" : "Starting";
    }
    if (m->hot) {
        meter_set_text(m, &m->level_hot_text, gsp_meter_level_hot_set_text, level);
        meter_set_text(m, &m->word_hot_text, gsp_meter_word_hot_set_text, word);
    } else {
        meter_set_text(m, &m->level_text, gsp_meter_level_set_text, level);
        meter_set_text(m, &m->word_text, gsp_meter_word_set_text, word);
    }
    meter_set_text(m, &m->stats_text, gsp_meter_stats_set_text, stats);
}

/* Orange from Warn at, back to white a little below it; buzz on the way in and
 * every few seconds while it stays loud. */
static void update_warning(struct app_meter *m)
{
    const app_level_reading_t *r = &m->reading.level;
    bool hot = m->hot;
    if (!r->valid) {
        hot = false;
    } else if (r->level_db >= m->warn_db) {
        hot = true;
    } else if (r->level_db + WARN_HYSTERESIS_DB < m->warn_db) {
        hot = false;
    }
    if (hot && m->vibrate && m->vibrate_allowed &&
            (!m->hot || m->ticks - m->last_buzz_tick >= BUZZ_REPEAT_TICKS)) {
        m->source.buzz(m->source.ctx);
        m->last_buzz_tick = m->ticks;
        ++m->buzzes;
    }
    show_hot(m, hot);
}

/* --- lifecycle and events ------------------------------------------------ */

static void refresh(struct app_meter *m, bool history)
{
    m->source.read(m->source.ctx, m->warn_db, &m->reading);
    update_warning(m);
    meter_draw_live(m);
    if (history) {
        meter_draw_history(m);
    }
}

static void tick(esp_gsp_handle_t ui, void *ctx)
{
    (void)ui;
    struct app_meter *m = ctx;
    ++m->ticks;
    refresh(m, m->ticks % HISTORY_EVERY_TICKS == 0);
}

static void on_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    (void)ui;
    struct app_meter *m = ctx;
    if (gsp_meter_event_is_reset_stats(event)) {
        m->source.reset(m->source.ctx);
        ++m->resets;
        refresh(m, false);
    } else if (gsp_meter_event_is_warn_down(event)) {
        meter_settings_warn_step(m, -1);
    } else if (gsp_meter_event_is_warn_up(event)) {
        meter_settings_warn_step(m, 1);
    } else if (gsp_meter_event_is_vibrate_toggle(event)) {
        meter_settings_toggle_vibrate(m);
    } else if (gsp_meter_event_is_rotate_toggle(event)) {
        meter_settings_toggle_rotate(m);
    } else if (gsp_meter_event_is_dim_toggle(event)) {
        meter_settings_toggle_dim(m);
    }
}

static void reset_caches(struct app_meter *m)
{
    /* Every dot starts idle in the scene; warning ticks start black. */
    for (size_t i = 0; i < METER_RING_DOTS; ++i) {
        m->ring[i] = COLOR_DOT_IDLE;
    }
    for (size_t i = 0; i < METER_WARN_TICKS; ++i) {
        m->ticks_color[i] = COLOR_BLACK;
    }
    for (size_t i = 0; i < sizeof(m->hist) / sizeof(m->hist[0]); ++i) {
        m->hist[i] = COLOR_DOT_IDLE;
    }
}

static bool source_complete(const app_meter_source_t *s)
{
    return s->read && s->reset && s->buzz && s->warn_get && s->warn_set &&
           s->vibrate_allowed && s->vibrate_get && s->vibrate_set && s->rotate_get &&
           s->rotate_set && s->dim_get && s->dim_set;
}

esp_gsp_err_t app_meter_create(esp_gsp_handle_t ui, const app_meter_source_t *source,
                               app_meter_handle_t *out_handle)
{
    if (!out_handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_handle = NULL;
    if (!ui || !source || !source_complete(source)) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_meter *m = calloc(1, sizeof(*m));
    if (!m) {
        return ESP_GSP_ERR_NO_MEM;
    }
    m->ui = ui;
    m->source = *source;
    reset_caches(m);
    meter_settings_init(m);
    refresh(m, true);
    m->refresh_timer = esp_gsp_timer_create(ui, REFRESH_PERIOD_MS, tick, m);
    if (!m->refresh_timer) {
        free(m);
        return ESP_GSP_ERR_NO_MEM;
    }
    /* Publish only a fully initialized context; dispatch may start now. */
    const esp_gsp_err_t err = esp_gsp_on_event(ui, on_event, m);
    if (err != ESP_GSP_OK) {
        esp_gsp_timer_delete(ui, m->refresh_timer);
        free(m);
        return err;
    }
    *out_handle = m;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_meter_read(app_meter_handle_t handle, app_meter_snapshot_t *out_snapshot)
{
    if (!handle || !out_snapshot) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_snapshot = (app_meter_snapshot_t) {
        .valid = handle->reading.level.valid,
        .level_db = handle->reading.level.level_db,
        .too_loud = handle->hot,
        .warn_db = handle->warn_db,
        .vibrate = handle->vibrate,
        .ticks = handle->ticks,
        .buzzes = handle->buzzes,
        .resets = handle->resets,
        .setting_changes = handle->setting_changes,
        .last_error = handle->last_error,
    };
    return ESP_GSP_OK;
}

esp_gsp_err_t app_meter_destroy(app_meter_handle_t *handle)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_meter *m = *handle;
    if (!m) {
        return ESP_GSP_OK;
    }
    esp_gsp_err_t err = esp_gsp_on_event(m->ui, NULL, NULL);
    if (err != ESP_GSP_OK) {
        return err;
    }
    if (m->refresh_timer) {
        err = esp_gsp_timer_delete(m->ui, m->refresh_timer);
        if (err != ESP_GSP_OK) {
            return err;
        }
        m->refresh_timer = NULL;
    }
    free(m);
    *handle = NULL;
    return ESP_GSP_OK;
}
