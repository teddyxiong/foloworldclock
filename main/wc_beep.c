// main/wc_beep.c -- see wc_beep.h.
//
// The codec stays in software suspend between chimes; each chime wakes it,
// plays WC_CHIME_BEEPS short tones, pads with silence so the DMA drains, and
// suspends it again. Blocking PCM writes happen only in this task.
#include "wc_beep.h"

#include "wc_chime.h"

#include "bsp_audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <time.h>

static const char *TAG = "wc_beep";

#define CHUNK_SAMPLES 240
#define VOLUME_PERCENT 70
#define TONE_AMPLITUDE 16000
#define TAIL_SILENCE_MS 120
#define CHECK_PERIOD_MS 500
#define MIN_VALID_TIME 1735689600LL  // 2025-01-01T00:00:00Z

static TaskHandle_t s_task;
static volatile int s_zone;
static volatile bool s_enabled;
static int16_t s_chunk[CHUNK_SAMPLES];

static esp_err_t write_silence(int ms)
{
    memset(s_chunk, 0, sizeof(s_chunk));
    size_t left = (size_t)WC_CHIME_RATE * (size_t)ms / 1000;
    while (left > 0) {
        const size_t n = left < CHUNK_SAMPLES ? left : CHUNK_SAMPLES;
        const esp_err_t err = bsp_audio_write(s_chunk, n * sizeof(int16_t));
        if (err != ESP_OK) return err;
        left -= n;
    }
    return ESP_OK;
}

static esp_err_t write_tone(void)
{
    wc_tone_t tone;
    wc_tone_begin(&tone, WC_CHIME_HZ, WC_CHIME_RATE, WC_CHIME_BEEP_MS, TONE_AMPLITUDE);
    size_t n;
    while ((n = wc_tone_fill(&tone, s_chunk, CHUNK_SAMPLES)) > 0) {
        const esp_err_t err = bsp_audio_write(s_chunk, n * sizeof(int16_t));
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}

static void play_chime(void)
{
    esp_err_t err = bsp_audio_wake();
    if (err == ESP_OK) err = bsp_audio_set_format(WC_CHIME_RATE, 16, 1);
    if (err == ESP_OK) {
        bsp_audio_set_volume(VOLUME_PERCENT);
        for (int i = 0; i < WC_CHIME_BEEPS && err == ESP_OK; i++) {
            err = write_tone();
            if (err == ESP_OK) {
                err = write_silence(i + 1 < WC_CHIME_BEEPS ? WC_CHIME_GAP_MS : TAIL_SILENCE_MS);
            }
        }
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "报时播放失败: %s", esp_err_to_name(err));
    const esp_err_t sleep_err = bsp_audio_sleep();
    if (sleep_err != ESP_OK) ESP_LOGW(TAG, "音频休眠失败: %s", esp_err_to_name(sleep_err));
}

static void chime_task(void *arg)
{
    (void)arg;
    wc_chime_state_t state;
    wc_chime_init(&state);
    for (;;) {
        // A notification is a preview request; the timeout is the periodic check.
        if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(CHECK_PERIOD_MS)) > 0) {
            play_chime();
            continue;
        }
        const int64_t now = (int64_t)time(NULL);
        if (now < MIN_VALID_TIME) continue;
        if (wc_chime_due(&state, now, s_zone, s_enabled)) {
            ESP_LOGI(TAG, "整点报时");
            play_chime();
        }
    }
}

esp_err_t wc_beep_start(void)
{
    if (s_task) return ESP_OK;
    esp_err_t err = bsp_audio_init();
    if (err != ESP_OK) return err;
    // Suspend until the first chime so the idle codec stays quiet.
    err = bsp_audio_sleep();
    if (err != ESP_OK) ESP_LOGW(TAG, "音频休眠失败: %s", esp_err_to_name(err));
    if (xTaskCreate(chime_task, "wc_chime", 3072, NULL, 4, &s_task) != pdPASS) {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void wc_beep_configure(int zone, bool enabled)
{
    s_zone = zone;
    s_enabled = enabled;
}

void wc_beep_preview(void)
{
    if (s_task) xTaskNotifyGive(s_task);
}
