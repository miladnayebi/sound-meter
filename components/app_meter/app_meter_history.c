// SPDX-License-Identifier: Apache-2.0
/* The Last 2 min page: one column per 5 s, filled from the bottom up to the
 * loudest level in it, orange from Warn at; and the time over Warn at.
 * Runs only on the GSP UI loop. */

#include <stdio.h>

#include "app_meter_priv.h"

#define SECONDS_PER_MINUTE 60

/* Level of row r: rows span METER_HIST_LO_DB..METER_HIST_HI_DB evenly. */
static int row_db(int r)
{
    return METER_HIST_LO_DB +
           (r * (METER_HIST_HI_DB - METER_HIST_LO_DB) + (METER_HIST_ROWS - 1) / 2) /
           (METER_HIST_ROWS - 1);
}

void meter_draw_history(struct app_meter *m)
{
    const app_level_reading_t *r = &m->reading.level;
    for (int c = 0; c < METER_HIST_COLUMNS; ++c) {
        const uint8_t db = r->valid ? r->columns[c] : 0;
        for (int row = 0; row < METER_HIST_ROWS; ++row) {
            const int level = row_db(row);
            /* The bottom dot lights for any data, so quiet columns still show. */
            const bool lit = db != 0 && (row == 0 || db >= level);
            const uint32_t color = !lit ? COLOR_DOT_IDLE
                                   : level >= m->warn_db ? COLOR_ORANGE : COLOR_WHITE;
            const int i = row * METER_HIST_COLUMNS + c;
            meter_set_color(m, &m->hist[i], HIST_SET[i], color);
        }
    }
    char text[TEXT_CACHE_LEN];
    const unsigned over = r->valid ? r->over_s : 0;
    if (over == 0) {
        snprintf(text, sizeof(text), "Nothing over %u", (unsigned)m->warn_db);
    } else if (over < SECONDS_PER_MINUTE) {
        snprintf(text, sizeof(text), "%u s over %u", over, (unsigned)m->warn_db);
    } else {
        snprintf(text, sizeof(text), "%u min %u s over %u", over / SECONDS_PER_MINUTE,
                 over % SECONDS_PER_MINUTE, (unsigned)m->warn_db);
    }
    meter_set_text(m, &m->over_text, gsp_meter_over_set_text, text);
}
