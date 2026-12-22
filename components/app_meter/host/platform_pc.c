// SPDX-License-Identifier: Apache-2.0
/* Desktop sound source for the GSP simulator. The simulator has no
 * microphone, so this plays a synthetic 1 kHz tone, following a level pattern,
 * through the same A-weighting filter and meter the device uses. The meter
 * starts with two minutes of history so the Last 2 min page is filled.
 *
 * Environment variables:
 *   SOUND_METER_SIM_PATTERN  "calm" (default, about 50 dB), "loud" (about
 *                            90 dB) or "ramp" (40 to 100 dB every 24 s)
 *   SOUND_METER_SIM_MIC      "failed" shows No microphone; "starting" waits
 *                            SIM_START_DELAY_S for the first level
 *   SOUND_METER_SIM_WARN     starting Warn at level (default 85)
 *   SOUND_METER_SIM_HAPTICS  "off": haptics are off in Vibe Mode
 *   SOUND_METER_SIM_VIBRATE, SOUND_METER_SIM_ROTATE, SOUND_METER_SIM_DIM
 *                            "off" starts that setting off */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_level.h"
#include "app_meter.h"
#include "gsp_sim_bridge.h"

#define SIM_RATE 16000u
#define SIM_BLOCK_MS 10u
#define SIM_BLOCK_SAMPLES (SIM_RATE * SIM_BLOCK_MS / 1000u)
#define SIM_TONE_HZ 1000.0
#define SIM_OFFSET_DB 100.0f        /* a full-scale sine reads 97 dB */
#define SIM_MAX_CATCH_UP_MS 1000u   /* after a stall, skip rather than replay */
#define SIM_START_DELAY_S 2
#define PI 3.14159265358979323846

typedef enum { PATTERN_CALM, PATTERN_LOUD, PATTERN_RAMP } pattern_t;

/* The bridge ABI has no caller context. Keep only owned state here. */
static struct {
    app_meter_handle_t controller;
    app_level_filter_t filter;
    app_level_meter_t meter;
    pattern_t pattern;
    double phase;
    double played_s;            /* pattern time already played */
    struct timespec last;       /* wall clock at the last read */
    bool mic_failed;
    time_t start_at;            /* first level; 0 = from the start */
    uint8_t warn_db;
    bool haptics, vibrate, auto_rotate, dim_screen;
    unsigned buzzes;
} backend;

static double pattern_db(pattern_t pattern, double t)
{
    switch (pattern) {
    case PATTERN_LOUD:
        return 90.0 + 4.0 * sin(t * 0.9) + 2.0 * sin(t * 3.1);
    case PATTERN_RAMP:
        return 40.0 + fmod(t, 24.0) * 2.5;
    case PATTERN_CALM:
    default:
        return 50.0 + 6.0 * sin(t * 0.7) + 3.0 * sin(t * 2.3);
    }
}

/* A varied two minutes: talk, a loud passage, quiet. */
static double prefill_db(double t)
{
    if (t >= 40.0 && t < 55.0) {
        return 88.0 + 3.0 * sin(t * 1.7);
    }
    return 55.0 + 10.0 * sin(t * 0.11) + 4.0 * sin(t * 1.3);
}

static void play_block(double db)
{
    static float samples[SIM_BLOCK_SAMPLES];
    const double amplitude = sqrt(2.0 * pow(10.0, (db - SIM_OFFSET_DB) / 10.0));
    const double step = 2.0 * PI * SIM_TONE_HZ / SIM_RATE;
    for (unsigned n = 0; n < SIM_BLOCK_SAMPLES; ++n) {
        samples[n] = (float)(amplitude * sin(backend.phase));
        backend.phase = fmod(backend.phase + step, 2.0 * PI);
    }
    const float ms = app_level_filter_block(&backend.filter, samples, SIM_BLOCK_SAMPLES);
    app_level_meter_add(&backend.meter, ms, SIM_BLOCK_MS);
}

static unsigned elapsed_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    const long long ms = (now.tv_sec - backend.last.tv_sec) * 1000LL +
                         (now.tv_nsec - backend.last.tv_nsec) / 1000000LL;
    backend.last = now;
    return ms < 0 ? 0u : ms > SIM_MAX_CATCH_UP_MS ? SIM_MAX_CATCH_UP_MS : (unsigned)ms;
}

static void read_level(void *ctx, uint8_t warn_db, app_meter_reading_t *out)
{
    (void)ctx;
    memset(out, 0, sizeof(*out));
    if (backend.mic_failed) {
        out->failed = true;
        return;
    }
    if (backend.start_at && time(NULL) < backend.start_at) {
        elapsed_ms();
        return;
    }
    for (unsigned ms = elapsed_ms(); ms >= SIM_BLOCK_MS; ms -= SIM_BLOCK_MS) {
        play_block(pattern_db(backend.pattern, backend.played_s));
        backend.played_s += SIM_BLOCK_MS / 1000.0;
    }
    app_level_meter_read(&backend.meter, warn_db, &out->level);
}

static void reset_stats(void *ctx)
{
    (void)ctx;
    app_level_meter_reset(&backend.meter);
    fprintf(stderr, "meter_backend: max and average reset\n");
}

static void buzz(void *ctx)
{
    (void)ctx;
    ++backend.buzzes;
    fprintf(stderr, "meter_backend: buzz\n");
}

static uint8_t warn_get(void *ctx)
{
    (void)ctx;
    return backend.warn_db;
}

static bool warn_set(void *ctx, uint8_t warn_db)
{
    (void)ctx;
    backend.warn_db = warn_db;
    fprintf(stderr, "meter_backend: warn at %u\n", (unsigned)warn_db);
    return true;
}

static bool vibrate_allowed(void *ctx)
{
    (void)ctx;
    return backend.haptics;
}

#define SIM_BOOL_SETTING(field, label)                                                   \
    static bool field##_get(void *ctx)                                                   \
    {                                                                                    \
        (void)ctx;                                                                       \
        return backend.field;                                                            \
    }                                                                                    \
    static bool field##_set(void *ctx, bool enabled)                                     \
    {                                                                                    \
        (void)ctx;                                                                       \
        backend.field = enabled;                                                         \
        fprintf(stderr, "meter_backend: " label " %s\n", enabled ? "on" : "off");       \
        return true;                                                                     \
    }

SIM_BOOL_SETTING(vibrate, "vibrate")
SIM_BOOL_SETTING(auto_rotate, "auto-rotate")
SIM_BOOL_SETTING(dim_screen, "dim screen")

static bool env_is(const char *name, const char *value)
{
    const char *set = getenv(name);
    return set && strcmp(set, value) == 0;
}

static void configure_from_environment(void)
{
    backend.pattern = env_is("SOUND_METER_SIM_PATTERN", "loud") ? PATTERN_LOUD
                      : env_is("SOUND_METER_SIM_PATTERN", "ramp") ? PATTERN_RAMP
                      : PATTERN_CALM;
    backend.mic_failed = env_is("SOUND_METER_SIM_MIC", "failed");
    if (env_is("SOUND_METER_SIM_MIC", "starting")) {
        backend.start_at = time(NULL) + SIM_START_DELAY_S;
    }
    const char *warn = getenv("SOUND_METER_SIM_WARN");
    backend.warn_db = warn ? (uint8_t)atoi(warn) : APP_METER_WARN_DEFAULT_DB;
    backend.haptics = !env_is("SOUND_METER_SIM_HAPTICS", "off");
    backend.vibrate = !env_is("SOUND_METER_SIM_VIBRATE", "off");
    backend.auto_rotate = !env_is("SOUND_METER_SIM_ROTATE", "off");
    backend.dim_screen = !env_is("SOUND_METER_SIM_DIM", "off");
}

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    configure_from_environment();
    if (!app_level_filter_init(&backend.filter, SIM_RATE)) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    app_level_meter_init(&backend.meter, SIM_OFFSET_DB);
    if (!backend.mic_failed && !backend.start_at) {
        for (double t = 0.0; t < APP_LEVEL_HISTORY_S; t += SIM_BLOCK_MS / 1000.0) {
            play_block(prefill_db(t));
        }
        app_level_meter_reset(&backend.meter);  /* Max and Avg start with the live part */
    }
    clock_gettime(CLOCK_MONOTONIC, &backend.last);
    const app_meter_source_t source = {
        .read = read_level, .reset = reset_stats, .buzz = buzz,
        .warn_get = warn_get, .warn_set = warn_set, .vibrate_allowed = vibrate_allowed,
        .vibrate_get = vibrate_get, .vibrate_set = vibrate_set,
        .rotate_get = auto_rotate_get, .rotate_set = auto_rotate_set,
        .dim_get = dim_screen_get, .dim_set = dim_screen_set,
    };
    return app_meter_create(ui, &source, &backend.controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    app_meter_snapshot_t s;
    if (app_meter_read(backend.controller, &s) == ESP_GSP_OK) {
        fprintf(stderr, "meter_backend: valid=%d level=%u too_loud=%d warn=%u vibrate=%d "
                "ticks=%u buzzes=%u resets=%u setting_changes=%u last_error=%d\n",
                (int)s.valid, (unsigned)s.level_db, (int)s.too_loud, (unsigned)s.warn_db,
                (int)s.vibrate, (unsigned)s.ticks, (unsigned)s.buzzes, (unsigned)s.resets,
                (unsigned)s.setting_changes, (int)s.last_error);
    }
    /* The bridge calls deinit after poll exits; no callbacks can use the state. */
    const esp_gsp_err_t err = app_meter_destroy(&backend.controller);
    if (err != ESP_GSP_OK) {
        fprintf(stderr, "meter_backend: cleanup failed (%d)\n", err);
    }
}
