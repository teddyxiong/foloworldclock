// main/wc_holiday.h -- Chinese lunar date and holiday lookup for China and Ireland.
// Pure C (no ESP-IDF/LVGL) so it is covered by host tests.
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    int year;
    int month;  // 1..12
    int day;    // 1..30
    bool leap;  // leap (闰) month
} wc_lunar_date_t;

#define WC_HOLIDAY_MAX 2

typedef struct {
    const char *names[WC_HOLIDAY_MAX];     // Chinese
    const char *names_en[WC_HOLIDAY_MAX];  // English (ASCII)
    size_t count;
    bool is_public;  // at least one entry is a public holiday
} wc_holidays_t;

// Gregorian 2000-01-01 .. 2100-12-31. Returns false outside that range.
bool wc_lunar_from_solar(int y, int m, int d, wc_lunar_date_t *out);

// "冬月廿一", "闰四月初一".
void wc_lunar_format(const wc_lunar_date_t *ld, char *buf, size_t len);
// Chinese as above, or English "Lunar 11/21", "Lunar leap 4/1" (lang: wc_lang_t).
void wc_lunar_format_lang(const wc_lunar_date_t *ld, int lang, char *buf, size_t len);

// Western (Gregorian) Easter Sunday.
void wc_easter(int y, int *month, int *day);

// Holidays of a region (wc_region_t) on a local date, most important first.
void wc_holidays_on(int region, int y, int m, int d, wc_holidays_t *out);

// First holiday strictly after the given date, searching at most max_days ahead.
// Returns false when none is found (or the region has no calendar).
// The name is in `lang` (wc_lang_t).
bool wc_next_holiday(int region, int y, int m, int d, int max_days, int lang, int *days_ahead,
                     const char **name);
