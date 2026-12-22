// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>

#include "app_buzz.h"
#include "app_display.h"
#include "app_meter.h"
#include "app_mic.h"
#include "app_orient.h"
#include "app_screen.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "iris_ota_support.h"
#include "iris_screen_mirror.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ui_bundle.h"

#define NVS_NAMESPACE "sound_meter"     /* shared with app_orient and app_screen */
#define NVS_KEY_WARN "warn"             /* u8, Warn at in dB */
#define NVS_KEY_VIBRATE "vibrate"       /* u8, default 1 */

static const char *TAG = "sound_meter";

/* The composition root retains owned handles, never controller internals. */
static struct {
    esp_gsp_handle_t ui;
    app_meter_handle_t meter;
} application;

/* This app's own settings; only the UI loop reads or writes them after start. */
static struct {
    uint8_t warn_db;
    bool vibrate;
} s_settings = { APP_METER_WARN_DEFAULT_DB, true };

static void load_settings(void)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return;                         /* first start: defaults */
    }
    uint8_t value;
    if (nvs_get_u8(nvs, NVS_KEY_WARN, &value) == ESP_OK) {
        s_settings.warn_db = value;     /* app_meter checks the range */
    }
    if (nvs_get_u8(nvs, NVS_KEY_VIBRATE, &value) == ESP_OK) {
        s_settings.vibrate = value != 0;
    }
    nvs_close(nvs);
}

static esp_err_t save_u8(const char *key, uint8_t value)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs, key, value);
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Setting %s not saved (%s)", key, esp_err_to_name(err));
    }
    return err;
}

/* --- adapters for app_meter; run on the UI loop ---------------------------- */

static void read_level(void *ctx, uint8_t warn_db, app_meter_reading_t *out)
{
    (void)ctx;
    const app_mic_state_t state = app_mic_read(warn_db, &out->level);
    out->failed = state == APP_MIC_FAILED;
}

static void reset_stats(void *ctx)
{
    (void)ctx;
    app_mic_reset();
}

static void buzz(void *ctx)
{
    (void)ctx;
    app_buzz_pulse();
}

static uint8_t get_warn(void *ctx)
{
    (void)ctx;
    return s_settings.warn_db;
}

static bool set_warn(void *ctx, uint8_t warn_db)
{
    (void)ctx;
    if (save_u8(NVS_KEY_WARN, warn_db) != ESP_OK) {
        return false;
    }
    s_settings.warn_db = warn_db;
    return true;
}

static bool vibrate_allowed(void *ctx)
{
    (void)ctx;
    return app_buzz_available();
}

static bool get_vibrate(void *ctx)
{
    (void)ctx;
    return s_settings.vibrate;
}

static bool set_vibrate(void *ctx, bool enabled)
{
    (void)ctx;
    if (save_u8(NVS_KEY_VIBRATE, enabled ? 1 : 0) != ESP_OK) {
        return false;
    }
    s_settings.vibrate = enabled;
    return true;
}

static bool get_auto_rotate(void *ctx)
{
    (void)ctx;
    return app_orient_auto_get();
}

static bool set_auto_rotate(void *ctx, bool enabled)
{
    (void)ctx;
    const esp_err_t err = app_orient_auto_set(enabled);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Auto-rotate not changed (%s)", esp_err_to_name(err));
    }
    return err == ESP_OK;
}

static bool get_dim_screen(void *ctx)
{
    (void)ctx;
    return app_screen_dim_get();
}

static bool set_dim_screen(void *ctx, bool enabled)
{
    (void)ctx;
    const esp_err_t err = app_screen_dim_set(enabled);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Dim screen not changed (%s)", esp_err_to_name(err));
    }
    return err == ESP_OK;
}

/* Runs on the orientation task: the only caller of app_display_set_turn(). */
static esp_err_t turn_display(void *ctx, app_orient_turn_t turn)
{
    (void)ctx;
    return app_display_set_turn(application.ui, (uint16_t)turn);
}

/* Runs on the screen task: the only caller after GSP starts. */
static esp_err_t set_screen_brightness(void *ctx, uint8_t percent)
{
    (void)ctx;
    return app_display_set_brightness(application.ui, percent);
}

void app_main(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init());
    /* Recovery must remain reachable even when the UI bundle cannot be loaded. */
    iris_ota_support_start();
    load_settings();
    /* A failed microphone shows "No microphone"; a failed motor just stays still. */
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_mic_start());
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_buzz_start());

    esp_gsp_config_t config;
    const esp_err_t err = ui_bundle_open(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "GSP UI unavailable (0x%x); Recovery RPC remains active", err);
        return;
    }
    esp_gsp_esp_lcd_config_t display;
    const esp_err_t display_err = app_display_init(&display);
    if (display_err != ESP_OK) {
        ESP_LOGE(TAG, "Display unavailable (0x%x); Recovery RPC remains active", display_err);
        return;
    }
    /* Follow the board: Vibe Mode's brightness now, its screen timeout once
     * the UI runs. A failed brightness write leaves the boot brightness. */
    app_screen_prefs_t screen;
    app_screen_prefs_load(&screen);
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_display_set_brightness(NULL, screen.brightness));
    app_screen_attach_touch(display.touch);
    ESP_ERROR_CHECK(iris_screen_mirror_init());
    ESP_ERROR_CHECK(esp_gsp_esp_lcd_start(&config, &display, &application.ui));
    ESP_ERROR_CHECK(iris_screen_mirror_attach(application.ui));
    /* Without the orientation task the picture simply stays upright. */
    const app_orient_config_t orient = { .apply = turn_display };
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_orient_start(&orient));
    /* Without the screen task the screen simply never dims. */
    const app_screen_config_t screen_config = { .prefs = screen, .apply = set_screen_brightness };
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_screen_start(&screen_config));
    const app_meter_source_t source = {
        .read = read_level, .reset = reset_stats, .buzz = buzz,
        .warn_get = get_warn, .warn_set = set_warn, .vibrate_allowed = vibrate_allowed,
        .vibrate_get = get_vibrate, .vibrate_set = set_vibrate,
        .rotate_get = get_auto_rotate, .rotate_set = set_auto_rotate,
        .dim_get = get_dim_screen, .dim_set = set_dim_screen,
    };
    ESP_ERROR_CHECK(app_meter_create(application.ui, &source, &application.meter));
    /* GSP retains the timer context. Device UI/controller live until reboot;
     * teardown requires quiescing GSP before app_meter_destroy(), then closing UI. */
    ESP_LOGI(TAG, "Sound Meter ready");
}
