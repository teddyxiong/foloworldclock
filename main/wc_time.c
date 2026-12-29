// main/wc_time.c -- see wc_time.h.
#include "wc_time.h"

#include <stdio.h>

static const wc_zone_t ZONES[WC_ZONE_COUNT] = {
    [WC_ZONE_BEIJING]     = { "北京", "Beijing",   480, WC_DST_NONE, WC_REGION_CN },
    [WC_ZONE_IRELAND]     = { "爱尔兰", "Ireland",   0, WC_DST_EU,   WC_REGION_IE },
    [WC_ZONE_LONDON]      = { "伦敦", "London",     0, WC_DST_EU,   WC_REGION_NONE },
    [WC_ZONE_PARIS]       = { "巴黎", "Paris",    60, WC_DST_EU,   WC_REGION_NONE },
    [WC_ZONE_BERLIN]      = { "柏林", "Berlin",    60, WC_DST_EU,   WC_REGION_NONE },
    [WC_ZONE_MOSCOW]      = { "莫斯科", "Moscow", 180, WC_DST_NONE, WC_REGION_NONE },
    [WC_ZONE_DUBAI]       = { "迪拜", "Dubai",   240, WC_DST_NONE, WC_REGION_NONE },
    [WC_ZONE_NEW_DELHI]   = { "新德里", "Delhi", 330, WC_DST_NONE, WC_REGION_NONE },
    [WC_ZONE_SINGAPORE]   = { "新加坡", "Singapore", 480, WC_DST_NONE, WC_REGION_NONE },
    [WC_ZONE_HONG_KONG]   = { "香港", "Hong Kong",   480, WC_DST_NONE, WC_REGION_CN },
    [WC_ZONE_TOKYO]       = { "东京", "Tokyo",   540, WC_DST_NONE, WC_REGION_NONE },
    [WC_ZONE_SEOUL]       = { "首尔", "Seoul",   540, WC_DST_NONE, WC_REGION_NONE },
    [WC_ZONE_SYDNEY]      = { "悉尼", "Sydney",   600, WC_DST_AU,   WC_REGION_NONE },
    [WC_ZONE_AUCKLAND]    = { "奥克兰", "Auckland", 720, WC_DST_NZ,   WC_REGION_NONE },
    [WC_ZONE_NEW_YORK]    = { "纽约", "New York",  -300, WC_DST_US,   WC_REGION_NONE },
    [WC_ZONE_CHICAGO]     = { "芝加哥", "Chicago", -360, WC_DST_US,  WC_REGION_NONE },
    [WC_ZONE_LOS_ANGELES] = { "洛杉矶", "Los Angeles", -480, WC_DST_US,  WC_REGION_NONE },
    [WC_ZONE_SAO_PAULO]   = { "圣保罗", "Sao Paulo", -180, WC_DST_NONE, WC_REGION_NONE },
    [WC_ZONE_UTC]         = { "UTC", "UTC",      0, WC_DST_NONE, WC_REGION_NONE },
};

const wc_zone_t *wc_zone_get(int id)
{
    if (id < 0 || id >= WC_ZONE_COUNT) return NULL;
    return &ZONES[id];
}

// Howard Hinnant's days_from_civil / civil_from_days.
int64_t wc_days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void wc_civil_from_days(int64_t z, int *y, int *m, int *d)
{
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int dd = (int)(doy - (153 * mp + 2) / 5 + 1);
    const int mm = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yoe + era * 400) + (mm <= 2);
    *m = mm;
    *d = dd;
}

static int64_t floor_div(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

void wc_civil_from_seconds(int64_t seconds, wc_civil_t *out)
{
    const int64_t days = floor_div(seconds, 86400);
    const int64_t rem = seconds - days * 86400;
    wc_civil_from_days(days, &out->year, &out->month, &out->day);
    out->hour = (int)(rem / 3600);
    out->minute = (int)(rem % 3600 / 60);
    out->second = (int)(rem % 60);
    out->weekday = (int)(((days % 7) + 7 + 4) % 7);  // 1970-01-01 was Thursday
}

int wc_weekday(int y, int m, int d)
{
    const int64_t days = wc_days_from_civil(y, m, d);
    return (int)(((days % 7) + 7 + 4) % 7);
}

int wc_days_in_month(int y, int m)
{
    static const int DAYS[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2) {
        const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        return leap ? 29 : 28;
    }
    return DAYS[m - 1];
}

int wc_nth_weekday(int y, int m, int weekday, int n)
{
    if (n < 0) {
        const int last = wc_days_in_month(y, m);
        const int wd = wc_weekday(y, m, last);
        return last - ((wd - weekday + 7) % 7);
    }
    const int first_wd = wc_weekday(y, m, 1);
    return 1 + (weekday - first_wd + 7) % 7 + (n - 1) * 7;
}

// UTC instant of local wall time (y-m-d hh:00) at the given offset.
static int64_t utc_of(int y, int m, int d, int hour, int offset_min)
{
    return wc_days_from_civil(y, m, d) * 86400 + hour * 3600 - offset_min * 60;
}

static bool dst_active(const wc_zone_t *z, int64_t utc)
{
    if (z->dst_rule == WC_DST_NONE) return false;
    wc_civil_t c;
    wc_civil_from_seconds(utc + z->std_offset_min * 60, &c);
    const int y = c.year;
    const int std = z->std_offset_min;
    const int dst = std + 60;
    int64_t start;
    int64_t end;
    switch (z->dst_rule) {
    case WC_DST_EU:
        start = utc_of(y, 3, wc_nth_weekday(y, 3, 0, -1), 1, 0);
        end = utc_of(y, 10, wc_nth_weekday(y, 10, 0, -1), 1, 0);
        return utc >= start && utc < end;
    case WC_DST_US:
        start = utc_of(y, 3, wc_nth_weekday(y, 3, 0, 2), 2, std);
        end = utc_of(y, 11, wc_nth_weekday(y, 11, 0, 1), 2, dst);
        return utc >= start && utc < end;
    case WC_DST_AU:
        end = utc_of(y, 4, wc_nth_weekday(y, 4, 0, 1), 3, dst);
        start = utc_of(y, 10, wc_nth_weekday(y, 10, 0, 1), 2, std);
        return utc < end || utc >= start;
    case WC_DST_NZ:
        end = utc_of(y, 4, wc_nth_weekday(y, 4, 0, 1), 3, dst);
        start = utc_of(y, 9, wc_nth_weekday(y, 9, 0, -1), 2, std);
        return utc < end || utc >= start;
    default:
        return false;
    }
}

int wc_zone_offset_min(int id, int64_t utc, bool *dst)
{
    const wc_zone_t *z = wc_zone_get(id);
    if (!z) {
        if (dst) *dst = false;
        return 0;
    }
    const bool on = dst_active(z, utc);
    if (dst) *dst = on;
    return z->std_offset_min + (on ? 60 : 0);
}

bool wc_zone_local(int id, int64_t utc, wc_civil_t *out, int *offset_min, bool *dst)
{
    if (!wc_zone_get(id)) return false;
    bool on = false;
    const int off = wc_zone_offset_min(id, utc, &on);
    wc_civil_from_seconds(utc + (int64_t)off * 60, out);
    if (offset_min) *offset_min = off;
    if (dst) *dst = on;
    return true;
}

void wc_format_offset_short(int offset_min, char *buf, size_t len)
{
    if (!buf || len == 0) return;
    const char sign = offset_min < 0 ? '-' : '+';
    const int a = offset_min < 0 ? -offset_min : offset_min;
    if (a % 60) {
        snprintf(buf, len, "%c%d:%02d", sign, a / 60, a % 60);
    } else {
        snprintf(buf, len, "%c%d", sign, a / 60);
    }
}

void wc_format_offset(int offset_min, char *buf, size_t len)
{
    if (!buf || len == 0) return;
    char tail[12];
    wc_format_offset_short(offset_min, tail, sizeof(tail));
    snprintf(buf, len, "UTC%s", tail);
}

const char *wc_weekday_name_lang(int weekday, int lang)
{
    static const char *const EN[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    if (lang != WC_LANG_EN) return wc_weekday_name(weekday);
    if (weekday < 0 || weekday > 6) return "";
    return EN[weekday];
}

const char *wc_zone_name(int id, int lang)
{
    const wc_zone_t *z = wc_zone_get(id);
    if (!z) return "";
    return lang == WC_LANG_EN ? z->name_en : z->name;
}

const char *wc_weekday_name(int weekday)
{
    static const char *const NAMES[7] = {
        "周日", "周一", "周二", "周三", "周四", "周五", "周六",
    };
    if (weekday < 0 || weekday > 6) return "";
    return NAMES[weekday];
}
