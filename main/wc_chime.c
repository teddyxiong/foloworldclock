// main/wc_chime.c -- see wc_chime.h.
#include "wc_chime.h"

#include "wc_time.h"

#include <string.h>

bool wc_chime_quiet_hour(int hour)
{
    return hour >= WC_QUIET_START_HOUR || hour < WC_QUIET_END_HOUR;
}

void wc_chime_init(wc_chime_state_t *s)
{
    s->last_hour = INT64_MIN;
}

static int64_t floor_div(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

bool wc_chime_due(wc_chime_state_t *s, int64_t utc, int zone, bool enabled)
{
    const int64_t local = utc + (int64_t)wc_zone_offset_min(zone, utc, NULL) * 60;
    const int64_t hour_index = floor_div(local, 3600);
    if (hour_index == s->last_hour) return false;
    s->last_hour = hour_index;
    const int64_t into_hour = local - hour_index * 3600;
    const int hour = (int)(((hour_index % 24) + 24) % 24);
    return enabled && into_hour < 60 && !wc_chime_quiet_hour(hour);
}

static const int16_t SINE64[64] = {
         0,   3212,   6393,   9512,  12539,  15446,  18204,  20787,
     23170,  25329,  27245,  28898,  30273,  31356,  32137,  32609,
     32767,  32609,  32137,  31356,  30273,  28898,  27245,  25329,
     23170,  20787,  18204,  15446,  12539,   9512,   6393,   3212,
         0,  -3212,  -6393,  -9512, -12539, -15446, -18204, -20787,
    -23170, -25329, -27245, -28898, -30273, -31356, -32137, -32609,
    -32767, -32609, -32137, -31356, -30273, -28898, -27245, -25329,
    -23170, -20787, -18204, -15446, -12539,  -9512,  -6393,  -3212,
};

void wc_tone_begin(wc_tone_t *t, int hz, int rate, int ms, int16_t amp)
{
    memset(t, 0, sizeof(*t));
    if (hz <= 0 || rate <= 0 || ms <= 0) return;
    // 32-bit phase accumulator; the top 6 bits index the table.
    t->step = (uint32_t)(((uint64_t)hz << 32) / (uint64_t)rate);
    t->total = (size_t)rate * (size_t)ms / 1000;
    t->fade = (size_t)rate * 5 / 1000;  // 5 ms
    if (t->fade * 2 > t->total) t->fade = t->total / 2;
    t->amp = amp;
}

size_t wc_tone_fill(wc_tone_t *t, int16_t *out, size_t max)
{
    size_t n = 0;
    while (n < max && t->pos < t->total) {
        int32_t env = t->amp;
        const size_t left = t->total - t->pos;
        if (t->fade && t->pos < t->fade) {
            env = (int32_t)((int64_t)t->amp * (int64_t)t->pos / (int64_t)t->fade);
        } else if (t->fade && left <= t->fade) {
            env = (int32_t)((int64_t)t->amp * (int64_t)(left - 1) / (int64_t)t->fade);
        }
        const int32_t sample = SINE64[t->phase >> 26];
        out[n++] = (int16_t)(sample * env / 32767);
        t->phase += t->step;
        t->pos++;
    }
    return n;
}
