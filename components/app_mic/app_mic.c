// SPDX-License-Identifier: Apache-2.0
/* Microphone service. One task owns the codec and both channel filters; the
 * meter is shared with readers behind s_mic.lock. */
#include "app_mic.h"

#include <string.h>

#include "bsp/esp_mosaico.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define SAMPLE_RATE BSP_AUDIO_DEFAULT_SAMPLE_RATE
#define CHANNELS 2
#define BLOCK_MS 10u
#define BLOCK_FRAMES (SAMPLE_RATE * BLOCK_MS / 1000u)
#define FULL_SCALE 32768.0f
#define SETTLE_MS 300u              /* skip the codec's start-up thump */
#define MAX_READ_FAILURES 50        /* about half a second of errors in a row */
#define TASK_STACK_BYTES 4096
#define TASK_PRIORITY 6
/* Calibration. MIC_GAIN_DB is the codec's input gain; CAL_OFFSET_DB is the dB
 * SPL that a full-scale (RMS 1.0) A-weighted signal stands for at that gain.
 * Set against a phone sound meter app (dB(A), Fast) side by side: the first
 * guess, 112, read 6, 6 and 5 dB high at about 42, 64 and 85 dB, so it is 106.
 * An estimate, not a certified measurement. */
#define MIC_GAIN_DB 24.0f
#define CAL_OFFSET_DB 106.0f

static const char *TAG = "app_mic";

static struct {
    SemaphoreHandle_t lock;         /* guards meter and state */
    app_level_meter_t meter;
    app_mic_state_t state;
    bool started;
} s_mic;

/* Task-owned; never touched by readers. */
static struct {
    esp_codec_dev_handle_t codec;
    app_level_filter_t filter[CHANNELS];
    int16_t pcm[BLOCK_FRAMES * CHANNELS];
    float samples[CHANNELS][BLOCK_FRAMES];
} s_task;

static void set_state(app_mic_state_t state)
{
    xSemaphoreTake(s_mic.lock, portMAX_DELAY);
    s_mic.state = state;
    xSemaphoreGive(s_mic.lock);
}

/* The louder channel's A-weighted mean square: the ES8311 has one microphone,
 * and which I2S slot carries it is not assumed. */
static float process_block(void)
{
    for (unsigned n = 0; n < BLOCK_FRAMES; ++n) {
        for (unsigned c = 0; c < CHANNELS; ++c) {
            s_task.samples[c][n] = s_task.pcm[n * CHANNELS + c] / FULL_SCALE;
        }
    }
    float loudest = 0.0f;
    for (unsigned c = 0; c < CHANNELS; ++c) {
        const float ms = app_level_filter_block(&s_task.filter[c], s_task.samples[c], BLOCK_FRAMES);
        if (ms > loudest) {
            loudest = ms;
        }
    }
    return loudest;
}

static void mic_task(void *arg)
{
    (void)arg;
    unsigned settled_ms = 0;
    int failures = 0;
    for (;;) {
        const int ret = esp_codec_dev_read(s_task.codec, s_task.pcm, sizeof(s_task.pcm));
        if (ret != ESP_CODEC_DEV_OK) {
            if (++failures == MAX_READ_FAILURES) {
                ESP_LOGE(TAG, "microphone stopped delivering (%d)", ret);
                set_state(APP_MIC_FAILED);
            }
            vTaskDelay(pdMS_TO_TICKS(BLOCK_MS));
            continue;
        }
        if (failures >= MAX_READ_FAILURES) {
            ESP_LOGI(TAG, "microphone delivering again");
        }
        failures = 0;
        const float mean_square = process_block();
        if (settled_ms < SETTLE_MS) {
            settled_ms += BLOCK_MS;
            continue;
        }
        xSemaphoreTake(s_mic.lock, portMAX_DELAY);
        app_level_meter_add(&s_mic.meter, mean_square, BLOCK_MS);
        s_mic.state = APP_MIC_RUNNING;
        xSemaphoreGive(s_mic.lock);
    }
}

static esp_err_t open_codec(void)
{
    s_task.codec = bsp_audio_codec_microphone_init();
    if (!s_task.codec) {
        return ESP_ERR_NOT_FOUND;
    }
    esp_codec_dev_sample_info_t info = {
        .sample_rate = SAMPLE_RATE,
        .bits_per_sample = 16,
        .channel = CHANNELS,
        .channel_mask = 0,
    };
    int ret = esp_codec_dev_open(s_task.codec, &info);
    if (ret != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "open microphone failed (%d)", ret);
        return ESP_FAIL;
    }
    ret = esp_codec_dev_set_in_gain(s_task.codec, MIC_GAIN_DB);
    if (ret != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "set microphone gain failed (%d)", ret);
        esp_codec_dev_close(s_task.codec);
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t app_mic_start(void)
{
    if (s_mic.started) {
        return ESP_ERR_INVALID_STATE;
    }
    s_mic.lock = xSemaphoreCreateMutex();
    if (!s_mic.lock) {
        return ESP_ERR_NO_MEM;
    }
    s_mic.started = true;
    app_level_meter_init(&s_mic.meter, CAL_OFFSET_DB);
    s_mic.state = APP_MIC_FAILED;       /* until the task runs */
    for (unsigned c = 0; c < CHANNELS; ++c) {
        if (!app_level_filter_init(&s_task.filter[c], SAMPLE_RATE)) {
            return ESP_ERR_INVALID_ARG;
        }
    }
    esp_err_t err = open_codec();
    if (err != ESP_OK) {
        return err;
    }
    s_mic.state = APP_MIC_STARTING;
    if (xTaskCreate(mic_task, "sound_mic", TASK_STACK_BYTES, NULL, TASK_PRIORITY, NULL) != pdPASS) {
        esp_codec_dev_close(s_task.codec);
        s_mic.state = APP_MIC_FAILED;
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "microphone running: %u Hz, gain %.0f dB", (unsigned)SAMPLE_RATE,
             (double)MIC_GAIN_DB);
    return ESP_OK;
}

app_mic_state_t app_mic_read(uint8_t warn_db, app_level_reading_t *out)
{
    if (!s_mic.lock) {
        memset(out, 0, sizeof(*out));
        return APP_MIC_FAILED;
    }
    xSemaphoreTake(s_mic.lock, portMAX_DELAY);
    app_level_meter_read(&s_mic.meter, warn_db, out);
    const app_mic_state_t state = s_mic.state;
    xSemaphoreGive(s_mic.lock);
    return state;
}

void app_mic_reset(void)
{
    if (!s_mic.lock) {
        return;
    }
    xSemaphoreTake(s_mic.lock, portMAX_DELAY);
    app_level_meter_reset(&s_mic.meter);
    xSemaphoreGive(s_mic.lock);
}
