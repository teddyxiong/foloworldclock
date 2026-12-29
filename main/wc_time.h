// main/wc_time.h -- time-zone presets, daylight-saving rules and civil-date math.
// Pure C (no ESP-IDF/LVGL) so it is covered by host tests.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    WC_DST_NONE = 0,
    WC_DST_EU,  // last Sun Mar 01:00 UTC .. last Sun Oct 01:00 UTC
    WC_DST_US,  // 2nd Sun Mar 02:00 local .. 1st Sun Nov 02:00 local
    WC_DST_AU,  // 1st Sun Oct 02:00 local .. 1st Sun Apr 03:00 local (southern)
    WC_DST_NZ,  // last Sun Sep 02:00 local .. 1st Sun Apr 03:00 local (southern)
} wc_dst_rule_t;

// UI language; the value is persisted in the settings blob.
typedef enum {
    WC_LANG_ZH = 0,
    WC_LANG_EN,
    WC_LANG_COUNT,
} wc_lang_t;

typedef enum {
    WC_REGION_NONE = 0,
    WC_REGION_CN,
    WC_REGION_IE,
} wc_region_t;

// Order is persisted in NVS and mirrored by tools/gen_world_clock_data.py.
// Append new presets at the end only.
typedef enum {
    WC_ZONE_BEIJING = 0,
    WC_ZONE_IRELAND,
    WC_ZONE_LONDON,
    WC_ZONE_PARIS,
    WC_ZONE_BERLIN,
    WC_ZONE_MOSCOW,
    WC_ZONE_DUBAI,
    WC_ZONE_NEW_DELHI,
    WC_ZONE_SINGAPORE,
    WC_ZONE_HONG_KONG,
    WC_ZONE_TOKYO,
    WC_ZONE_SEOUL,
    WC_ZONE_SYDNEY,
    WC_ZONE_AUCKLAND,
    WC_ZONE_NEW_YORK,
    WC_ZONE_CHICAGO,
    WC_ZONE_LOS_ANGELES,
    WC_ZONE_SAO_PAULO,
    WC_ZONE_UTC,
    WC_ZONE_COUNT,
} wc_zone_id_t;

typedef struct {
    const char *name;        // UTF-8 display name (Chinese)
    const char *name_en;     // English display name (ASCII)
    int16_t std_offset_min;  // standard offset from UTC in minutes
    uint8_t dst_rule;        // wc_dst_rule_t; DST adds 60 minutes
    uint8_t region;          // wc_region_t, selects the holiday calendar
} wc_zone_t;

typedef struct {
    int year;
    int month;    // 1..12
    int day;      // 1..31
    int hour;
    int minute;
    int second;
    int weekday;  // 0 = Sunday .. 6 = Saturday
} wc_civil_t;

// NULL for an invalid id.
const wc_zone_t *wc_zone_get(int id);

// UTC offset (minutes) of a zone at a UTC instant; *dst (optional) reports DST.
int wc_zone_offset_min(int id, int64_t utc, bool *dst);

// Local civil time of a zone at a UTC instant. Returns false for an invalid id.
bool wc_zone_local(int id, int64_t utc, wc_civil_t *out, int *offset_min, bool *dst);

// Days since 1970-01-01 for a proleptic Gregorian date, and the inverse.
int64_t wc_days_from_civil(int y, int m, int d);
void wc_civil_from_days(int64_t days, int *y, int *m, int *d);
void wc_civil_from_seconds(int64_t seconds, wc_civil_t *out);

int wc_weekday(int y, int m, int d);  // 0 = Sunday
int wc_days_in_month(int y, int m);
// Day of month of the n-th (1..5) given weekday; n = -1 means the last one.
int wc_nth_weekday(int y, int m, int weekday, int n);

// "UTC+8", "UTC+5:30", "UTC-3", "UTC+0".
void wc_format_offset(int offset_min, char *buf, size_t len);
// Short form without the prefix: "+8", "+5:30", "-3", "+0".
void wc_format_offset_short(int offset_min, char *buf, size_t len);

// Weekday name such as "周二".
const char *wc_weekday_name(int weekday);
// "周二" / "Tue".
const char *wc_weekday_name_lang(int weekday, int lang);
// Zone display name in a language; "" for an invalid id.
const char *wc_zone_name(int id, int lang);
