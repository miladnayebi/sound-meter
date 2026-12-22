// SPDX-License-Identifier: Apache-2.0
/* Host test for app_level: cc -Iinclude test/test_app_level.c app_level.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "app_level.h"

#define RATE 48000
static int failures;

#define CHECK(cond, ...) do { if (!(cond)) { ++failures; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* Gain in dB of the filter for a steady sine at hz (after settling). */
static double sine_gain_db(double hz)
{
    app_level_filter_t f;
    app_level_filter_init(&f, RATE);
    static float buf[RATE];
    for (int n = 0; n < RATE; ++n) {
        buf[n] = (float)sin(2 * 3.14159265358979 * hz * n / RATE);
    }
    app_level_filter_block(&f, buf, RATE / 2);            /* settle */
    const float ms = app_level_filter_block(&f, buf + RATE / 2, RATE / 2);
    return 10 * log10(ms / 0.5);
}

int main(void)
{
    /* IEC 61672 A-weighting (class 1 tolerances are wider above 10 kHz). */
    const struct { double hz, db, tol; } A[] = {
        { 31.5, -39.4, 1.0 }, { 63, -26.2, 0.5 }, { 125, -16.1, 0.3 }, { 250, -8.6, 0.3 },
        { 500, -3.2, 0.2 }, { 1000, 0.0, 0.05 }, { 2000, 1.2, 0.2 }, { 4000, 1.0, 0.3 },
        { 8000, -1.1, 1.0 }, { 12500, -4.3, 3.0 },
    };
    for (size_t i = 0; i < sizeof(A) / sizeof(A[0]); ++i) {
        const double g = sine_gain_db(A[i].hz);
        printf("A(%6.0f Hz) = %6.2f dB (table %5.1f)\n", A[i].hz, g, A[i].db);
        CHECK(fabs(g - A[i].db) <= A[i].tol, "A-weighting at %.0f Hz: %.2f vs %.1f", A[i].hz, g, A[i].db);
    }
    app_level_filter_t bad;
    CHECK(!app_level_filter_init(&bad, 4000), "4 kHz rate must be refused");

    /* Meter: offset 100 dB; a 0.01 mean square is 80 dB. */
    static app_level_meter_t m;
    app_level_meter_init(&m, 100.0f);
    app_level_reading_t r;
    app_level_meter_read(&m, 85, &r);
    CHECK(!r.valid, "no level before the first block");
    for (int t = 0; t < 300; ++t) {                     /* 3 s at 60 dB */
        app_level_meter_add(&m, 1e-4f, 10);
    }
    app_level_meter_read(&m, 85, &r);
    CHECK(r.valid && r.level_db == 60 && r.max_db == 60 && r.avg_db == 60,
          "steady 60 dB: level %u max %u avg %u", r.level_db, r.max_db, r.avg_db);
    for (int t = 0; t < 100; ++t) {                     /* 1 s at 90 dB */
        app_level_meter_add(&m, 0.1f, 10);
    }
    app_level_meter_read(&m, 85, &r);
    CHECK(r.level_db == 90 && r.peak_db == 90 && r.max_db == 90, "loud: %u %u %u",
          r.level_db, r.peak_db, r.max_db);
    /* Energy average of 3 s at 60 and 1 s at 90: 10log10((3e-4 + 0.1) / 4) + 100. */
    CHECK(r.avg_db == 84, "average %u, want 84", r.avg_db);
    CHECK(r.over_s == 1, "over_s %u, want 1 (1 s at 90 dB)", r.over_s);
    /* Fast weighting: 125 ms after dropping to 60 dB the level is still high. */
    for (int t = 0; t < 12; ++t) {
        app_level_meter_add(&m, 1e-4f, 10);
    }
    app_level_meter_read(&m, 85, &r);
    CHECK(r.level_db > 80 && r.level_db < 90 && r.peak_db == 90, "decay: level %u peak %u",
          r.level_db, r.peak_db);
    for (int t = 0; t < 150; ++t) {                     /* peak held for 2 s */
        app_level_meter_add(&m, 1e-4f, 10);
    }
    app_level_meter_read(&m, 85, &r);
    CHECK(r.peak_db == 90, "peak held at 1.6 s: %u", r.peak_db);
    for (int t = 0; t < 300; ++t) {                     /* then falls to the level */
        app_level_meter_add(&m, 1e-4f, 10);
    }
    app_level_meter_read(&m, 85, &r);
    CHECK(r.peak_db == 60 && r.level_db == 60, "peak fell: %u", r.peak_db);
    app_level_meter_reset(&m);
    app_level_meter_add(&m, 1e-4f, 10);
    app_level_meter_read(&m, 85, &r);
    CHECK(r.max_db == 60 && r.avg_db == 60, "after reset max %u avg %u", r.max_db, r.avg_db);
    /* History: about 10 s of data, so only the newest columns hold anything; the
     * loud second ended 4.6 s ago and still falls in the newest 5 s column. */
    CHECK(r.columns[0] == 0, "oldest column should be empty, %u", r.columns[0]);
    int loud_col = -1;
    for (int c = 0; c < APP_LEVEL_COLUMNS; ++c) {
        if (r.columns[c] == 90) loud_col = c;
    }
    CHECK(loud_col == APP_LEVEL_COLUMNS - 1, "loud column %d", loud_col);
    CHECK(r.columns[APP_LEVEL_COLUMNS - 2] == 90 || r.columns[APP_LEVEL_COLUMNS - 2] == 60,
          "second newest column %u", r.columns[APP_LEVEL_COLUMNS - 2]);
    CHECK(r.columns[APP_LEVEL_COLUMNS - 3] == 0, "third newest column %u", r.columns[APP_LEVEL_COLUMNS - 3]);
    /* Bounds: silence and clipping clamp to the display range; NaN is ignored. */
    app_level_meter_init(&m, 100.0f);
    app_level_meter_add(&m, 0.0f, 10);
    app_level_meter_add(&m, NAN, 10);
    app_level_meter_read(&m, 85, &r);
    CHECK(r.level_db == APP_LEVEL_FLOOR_DB, "silence %u", r.level_db);
    app_level_meter_init(&m, 130.0f);
    app_level_meter_add(&m, 1.0f, 10);
    app_level_meter_read(&m, 85, &r);
    CHECK(r.level_db == APP_LEVEL_CEIL_DB, "clip %u", r.level_db);
    /* 3 minutes of data: the ring wraps and every column fills. */
    for (int t = 0; t < 18000; ++t) app_level_meter_add(&m, 1e-6f, 10);
    app_level_meter_read(&m, 85, &r);
    CHECK(r.columns[0] == 70 && r.over_s == 0, "wrapped: col0 %u over %u", r.columns[0], r.over_s);
    CHECK(app_level_word(30)[0] && app_level_word(120)[0], "words");
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}
