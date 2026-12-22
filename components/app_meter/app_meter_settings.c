// SPDX-License-Identifier: Apache-2.0
/* The Settings drawer: Warn at stepper and Vibrate, Auto-rotate and Dim screen
 * switches. The drawer opens and closes in the scene (pull from the bottom
 * edge, the tick closes it); this file keeps the controls in step with the
 * source. Runs only on the GSP UI loop. */

#include <stdio.h>

#include "app_meter_priv.h"

typedef esp_gsp_err_t (*visible_fn)(esp_gsp_handle_t, bool);

/* A switch row: the on/off icon and caption pairs. The scene starts with "on". */
typedef struct {
    visible_fn on, on_caption, off, off_caption;
} switch_row_t;

static const switch_row_t VIBRATE = {
    gsp_meter_vibrate_on_set_visible, gsp_meter_vibrate_on_caption_set_visible,
    gsp_meter_vibrate_off_set_visible, gsp_meter_vibrate_off_caption_set_visible,
};
static const switch_row_t ROTATE = {
    gsp_meter_rotate_on_set_visible, gsp_meter_rotate_on_caption_set_visible,
    gsp_meter_rotate_off_set_visible, gsp_meter_rotate_off_caption_set_visible,
};
static const switch_row_t DIM = {
    gsp_meter_dim_on_set_visible, gsp_meter_dim_on_caption_set_visible,
    gsp_meter_dim_off_set_visible, gsp_meter_dim_off_caption_set_visible,
};

static void show_switch(struct app_meter *m, const switch_row_t *row, bool on)
{
    meter_remember_error(m, row->on(m->ui, on));
    meter_remember_error(m, row->on_caption(m->ui, on));
    meter_remember_error(m, row->off(m->ui, !on));
    meter_remember_error(m, row->off_caption(m->ui, !on));
}

/* With haptics off in Vibe Mode the row shows off and says why. */
static void show_vibrate(struct app_meter *m)
{
    if (m->vibrate_allowed) {
        show_switch(m, &VIBRATE, m->vibrate);
        meter_remember_error(m, gsp_meter_vibrate_blocked_caption_set_visible(m->ui, false));
        return;
    }
    meter_remember_error(m, VIBRATE.on(m->ui, false));
    meter_remember_error(m, VIBRATE.on_caption(m->ui, false));
    meter_remember_error(m, VIBRATE.off(m->ui, true));
    meter_remember_error(m, VIBRATE.off_caption(m->ui, false));
    meter_remember_error(m, gsp_meter_vibrate_blocked_caption_set_visible(m->ui, true));
}

static uint8_t valid_warn(uint8_t db)
{
    if (db < APP_METER_WARN_MIN_DB || db > APP_METER_WARN_MAX_DB ||
            (db - APP_METER_WARN_MIN_DB) % APP_METER_WARN_STEP_DB != 0) {
        return APP_METER_WARN_DEFAULT_DB;
    }
    return db;
}

static void show_warn(struct app_meter *m)
{
    char text[TEXT_CACHE_LEN];
    snprintf(text, sizeof(text), "%u", (unsigned)m->warn_db);
    meter_set_text(m, &m->warn_text, gsp_meter_warn_value_set_text, text);
}

void meter_settings_init(struct app_meter *m)
{
    m->warn_db = valid_warn(m->source.warn_get(m->source.ctx));
    m->vibrate = m->source.vibrate_get(m->source.ctx);
    m->vibrate_allowed = m->source.vibrate_allowed(m->source.ctx);
    m->auto_rotate = m->source.rotate_get(m->source.ctx);
    m->dim_screen = m->source.dim_get(m->source.ctx);
    show_warn(m);
    show_vibrate(m);
    show_switch(m, &ROTATE, m->auto_rotate);
    show_switch(m, &DIM, m->dim_screen);
}

void meter_settings_warn_step(struct app_meter *m, int direction)
{
    const int wanted = m->warn_db + direction * APP_METER_WARN_STEP_DB;
    if (wanted < APP_METER_WARN_MIN_DB || wanted > APP_METER_WARN_MAX_DB) {
        return;                         /* already at the end of the range */
    }
    if (!m->source.warn_set(m->source.ctx, (uint8_t)wanted)) {
        meter_remember_error(m, ESP_GSP_ERR_INVALID_ARG);
        return;
    }
    ++m->setting_changes;
    m->warn_db = (uint8_t)wanted;
    show_warn(m);
    meter_draw_live(m);                 /* the ring's orange part and tick move */
    meter_draw_history(m);
}

/* A refused change keeps the switch showing the setting still in force. */
static bool toggle(struct app_meter *m, bool *shown, bool (*set)(void *ctx, bool value))
{
    const bool wanted = !*shown;
    if (!set(m->source.ctx, wanted)) {
        meter_remember_error(m, ESP_GSP_ERR_INVALID_ARG);
        return false;
    }
    ++m->setting_changes;
    *shown = wanted;
    return true;
}

void meter_settings_toggle_vibrate(struct app_meter *m)
{
    if (!m->vibrate_allowed) {
        return;                         /* off for the whole board in Vibe Mode */
    }
    if (toggle(m, &m->vibrate, m->source.vibrate_set)) {
        show_vibrate(m);
    }
}

void meter_settings_toggle_rotate(struct app_meter *m)
{
    if (toggle(m, &m->auto_rotate, m->source.rotate_set)) {
        show_switch(m, &ROTATE, m->auto_rotate);
    }
}

void meter_settings_toggle_dim(struct app_meter *m)
{
    if (toggle(m, &m->dim_screen, m->source.dim_set)) {
        show_switch(m, &DIM, m->dim_screen);
    }
}
