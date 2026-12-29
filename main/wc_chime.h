// main/wc_chime.h -- hourly chime timing and beep synthesis.
// Pure C (no ESP-IDF/LVGL) so it is covered by host tests.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Quiet hours in the local time of zone 1: from 22:00 until 07:00.
#define WC_QUIET_START_HOUR 22
#define WC_QUIET_END_HOUR 7

#define WC_CHIME_BEEPS 2
#define WC_CHIME_RATE 16000
#define WC_CHIME_HZ 1000
#define WC_CHIME_BEEP_MS 150
#define WC_CHIME_GAP_MS 150

bool wc_chime_quiet_hour(int hour);

typedef struct {
    int64_t last_hour;  // local hour index already handled
} wc_chime_state_t;

void wc_chime_init(wc_chime_state_t *s);
// Call at least every few seconds with the current UTC time. Returns true once
// per local hour of `zone`, within the first minute of the hour, when enabled
// and outside quiet hours.
bool wc_chime_due(wc_chime_state_t *s, int64_t utc, int zone, bool enabled);

// Sine tone with short linear fades (no clicks), produced in chunks.
typedef struct {
    uint32_t phase;
    uint32_t step;
    size_t pos;
    size_t total;
    size_t fade;
    int16_t amp;
} wc_tone_t;

void wc_tone_begin(wc_tone_t *t, int hz, int rate, int ms, int16_t amp);
// Writes up to max samples; returns the number written, 0 when the tone ended.
size_t wc_tone_fill(wc_tone_t *t, int16_t *out, size_t max);
