// SPDX-License-Identifier: Apache-2.0
/* Warning vibration. One task owns the motor; callers only notify it. */
#include "app_buzz.h"

#include "bsp/esp_mosaico.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

/* Vibe Mode's board-wide preferences; read-only here. */
#define VIBE_PARTITION "sysmeta"
#define VIBE_NAMESPACE "vibe_prefs"
#define VIBE_KEY_HAPTICS "haptics"      /* u32, default on */

#define PULSE_ON_MS 120
#define PULSE_GAP_MS 90
#define PULSES 2                        /* a short double buzz */
#define MOTOR_STRENGTH_PCT 80
#define TASK_STACK_BYTES 2560
#define TASK_PRIORITY 4

static const char *TAG = "app_buzz";
static TaskHandle_t s_task;

static bool vibe_haptics_enabled(void)
{
    uint32_t value = 1;
    nvs_handle_t nvs;
    esp_err_t err = nvs_flash_init_partition(VIBE_PARTITION);
    if (err == ESP_OK) {
        err = nvs_open_from_partition(VIBE_PARTITION, VIBE_NAMESPACE, NVS_READONLY, &nvs);
    }
    if (err == ESP_OK) {
        if (nvs_get_u32(nvs, VIBE_KEY_HAPTICS, &value) != ESP_OK) {
            value = 1;
        }
        nvs_close(nvs);
    }
    return value != 0;
}

static void buzz_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (int i = 0; i < PULSES; ++i) {
            if (i) {
                vTaskDelay(pdMS_TO_TICKS(PULSE_GAP_MS));
            }
            if (bsp_motor_set(true) != ESP_OK) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(PULSE_ON_MS));
            bsp_motor_set(false);
        }
        ulTaskNotifyTake(pdTRUE, 0);    /* requests during the pulse are absorbed */
    }
}

esp_err_t app_buzz_start(void)
{
    if (s_task) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!vibe_haptics_enabled()) {
        ESP_LOGI(TAG, "haptics off in Vibe Mode settings; no warning buzz");
        return ESP_OK;
    }
    esp_err_t err = bsp_motor_init();
    if (err == ESP_OK) {
        err = bsp_motor_set_strength(MOTOR_STRENGTH_PCT);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "motor unavailable (%s); no warning buzz", esp_err_to_name(err));
        return err;
    }
    if (xTaskCreate(buzz_task, "sound_buzz", TASK_STACK_BYTES, NULL, TASK_PRIORITY,
                    &s_task) != pdPASS) {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool app_buzz_available(void)
{
    return s_task != NULL;
}

void app_buzz_pulse(void)
{
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}
