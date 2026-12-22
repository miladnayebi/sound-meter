// SPDX-License-Identifier: Apache-2.0
#include "app_level.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846
#define MIN_RATE 8000u
#define MAX_RATE 192000u
#define FAST_TAU_MS 125.0f              /* IEC 61672 Fast time weighting */
#define TINY_ENERGY 1e-14               /* below the 16-bit floor; avoids log(0) */
#define REFERENCE_HZ 1000.0

/* IEC 61672 A-weighting pole frequencies (Hz). */
#define A_F1 20.598997
#define A_F2 107.65265
#define A_F3 737.86223
#define A_F4 12194.217

/* --- filter -------------------------------------------------------------- */

static double bilinear_pole(double hz, double k)
{
    const double w = 2.0 * PI * hz;
    return (k - w) / (k + w);
}

/* |B(e^jw) / A(e^jw)| of one biquad. */
static double biquad_gain(const double b[3], const double a[2], double omega)
{
    const double c1 = cos(omega), s1 = sin(omega), c2 = cos(2 * omega), s2 = sin(2 * omega);
    const double nr = b[0] + b[1] * c1 + b[2] * c2, ni = -(b[1] * s1 + b[2] * s2);
    const double dr = 1.0 + a[0] * c1 + a[1] * c2, di = -(a[0] * s1 + a[1] * s2);
    return sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
}

bool app_level_filter_init(app_level_filter_t *filter, uint32_t sample_rate)
{
    if (!filter || sample_rate < MIN_RATE || sample_rate > MAX_RATE) {
        return false;
    }
    /* Analog A-weighting: s^4 / ((s+w1)^2 (s+w2)(s+w3)(s+w4)^2), mapped with the
     * bilinear transform. Its two extra poles put two zeros at z = -1. */
    const double k = 2.0 * sample_rate;
    const double r1 = bilinear_pole(A_F1, k), r2 = bilinear_pole(A_F2, k);
    const double r3 = bilinear_pole(A_F3, k), r4 = bilinear_pole(A_F4, k);
    double b[3][3] = { { 1, -2, 1 }, { 1, -2, 1 }, { 1, 2, 1 } };
    const double a[3][2] = { { -2 * r1, r1 * r1 }, { -2 * r4, r4 * r4 }, { -(r2 + r3), r2 * r3 } };
    const double omega = 2.0 * PI * REFERENCE_HZ / sample_rate;
    double gain = 1.0;
    for (int s = 0; s < 3; ++s) {
        gain *= biquad_gain(b[s], a[s], omega);
    }
    for (int i = 0; i < 3; ++i) {
        b[2][i] /= gain;
    }
    memset(filter, 0, sizeof(*filter));
    for (int s = 0; s < 3; ++s) {
        for (int i = 0; i < 3; ++i) {
            filter->b[s][i] = (float)b[s][i];
        }
        filter->a[s][0] = (float)a[s][0];
        filter->a[s][1] = (float)a[s][1];
    }
    return true;
}

float app_level_filter_block(app_level_filter_t *filter, float *samples, size_t count)
{
    if (!filter || !samples || count == 0) {
        return 0.0f;
    }
    double sum = 0.0;
    for (size_t n = 0; n < count; ++n) {
        float x = samples[n];
        for (int s = 0; s < 3; ++s) {       /* direct form II transposed */
            const float y = filter->b[s][0] * x + filter->z[s][0];
            filter->z[s][0] = filter->b[s][1] * x - filter->a[s][0] * y + filter->z[s][1];
            filter->z[s][1] = filter->b[s][2] * x - filter->a[s][1] * y;
            x = y;
        }
        samples[n] = x;
        sum += (double)x * x;
    }
    return (float)(sum / (double)count);
}

/* --- meter --------------------------------------------------------------- */

static float energy_db(const app_level_meter_t *meter, double energy)
{
    return 10.0f * log10f((float)(energy > TINY_ENERGY ? energy : TINY_ENERGY)) +
           meter->offset_db;
}

uint8_t app_level_round_db(float db)
{
    if (!(db >= APP_LEVEL_FLOOR_DB)) {      /* also catches NaN */
        return APP_LEVEL_FLOOR_DB;
    }
    if (db >= APP_LEVEL_CEIL_DB) {
        return APP_LEVEL_CEIL_DB;
    }
    return (uint8_t)lroundf(db);
}

void app_level_meter_init(app_level_meter_t *meter, float offset_db)
{
    if (!meter) {
        return;
    }
    memset(meter, 0, sizeof(*meter));
    meter->offset_db = offset_db;
}

void app_level_meter_reset(app_level_meter_t *meter)
{
    if (!meter) {
        return;
    }
    meter->max_db = 0.0f;
    meter->sum_energy = 0.0;
    meter->sum_ms = 0.0;
}

static void update_peak(app_level_meter_t *meter, float level, uint32_t block_ms)
{
    if (level >= meter->peak_db) {
        meter->peak_db = level;
        meter->peak_age_ms = 0;
        return;
    }
    meter->peak_age_ms += block_ms;
    if (meter->peak_age_ms > APP_LEVEL_PEAK_HOLD_MS) {
        meter->peak_db -= APP_LEVEL_PEAK_FALL_DB_S * (float)block_ms / 1000.0f;
        if (meter->peak_db < level) {
            meter->peak_db = level;
        }
    }
}

void app_level_meter_add(app_level_meter_t *meter, float mean_square, uint32_t block_ms)
{
    if (!meter || block_ms == 0 || block_ms > 1000 || !(mean_square >= 0.0f)) {
        return;
    }
    const double alpha = 1.0 - exp(-(double)block_ms / FAST_TAU_MS);
    meter->fast = meter->has_level ? meter->fast + (mean_square - meter->fast) * alpha
                                   : mean_square;
    const float level = energy_db(meter, meter->fast);
    if (!meter->has_level) {
        meter->has_level = true;
        meter->peak_db = level;
        meter->max_db = level;
    }
    update_peak(meter, level, block_ms);
    if (meter->sum_ms == 0.0 || level > meter->max_db) {   /* first block after a reset */
        meter->max_db = level;
    }
    meter->sum_energy += (double)mean_square * block_ms;
    meter->sum_ms += block_ms;

    meter->tick_ms += block_ms;
    while (meter->tick_ms >= APP_LEVEL_TICK_MS) {
        meter->tick_ms -= APP_LEVEL_TICK_MS;
        meter->history[meter->history_head] = app_level_round_db(level);
        meter->history_head = (uint16_t)((meter->history_head + 1) % APP_LEVEL_HISTORY_TICKS);
        if (meter->history_count < APP_LEVEL_HISTORY_TICKS) {
            ++meter->history_count;
        }
    }
}

void app_level_meter_read(const app_level_meter_t *meter, uint8_t warn_db,
                          app_level_reading_t *out)
{
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (!meter || !meter->has_level) {
        return;
    }
    out->valid = true;
    out->level_db = app_level_round_db(energy_db(meter, meter->fast));
    out->peak_db = app_level_round_db(meter->peak_db);
    if (out->peak_db < out->level_db) {
        out->peak_db = out->level_db;
    }
    out->max_db = app_level_round_db(meter->max_db);
    out->avg_db = meter->sum_ms > 0.0 ? app_level_round_db(energy_db(meter,
                                                                     meter->sum_energy / meter->sum_ms))
                                      : out->level_db;
    unsigned over_ticks = 0;
    /* Window position p = 0 is the oldest of the full 2 minutes. */
    for (unsigned p = 0; p < APP_LEVEL_HISTORY_TICKS; ++p) {
        const unsigned age = APP_LEVEL_HISTORY_TICKS - 1 - p;       /* ticks ago */
        if (age >= meter->history_count) {
            continue;
        }
        const unsigned slot = (meter->history_head + APP_LEVEL_HISTORY_TICKS - 1 - age) %
                              APP_LEVEL_HISTORY_TICKS;
        const uint8_t db = meter->history[slot];
        uint8_t *column = &out->columns[p / APP_LEVEL_TICKS_PER_COLUMN];
        if (db > *column) {
            *column = db;
        }
        if (db >= warn_db) {
            ++over_ticks;
        }
    }
    out->over_s = (uint16_t)(over_ticks * APP_LEVEL_TICK_MS / 1000);
}

const char *app_level_word(uint8_t db)
{
    static const struct {
        uint8_t below;
        const char *word;
    } WORDS[] = {
        { 35, "Very quiet" }, { 45, "Quiet" }, { 55, "Calm" }, { 65, "Conversation" },
        { 75, "Busy room" }, { 85, "Busy street" }, { 95, "Loud" },
    };
    for (size_t i = 0; i < sizeof(WORDS) / sizeof(WORDS[0]); ++i) {
        if (db < WORDS[i].below) {
            return WORDS[i].word;
        }
    }
    return "Very loud";
}
