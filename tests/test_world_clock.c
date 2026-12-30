// Host tests for the world-clock pure logic: time zones, lunar calendar,
// holidays, settings state machine and card layout.
#include "wc_chime.h"
#include "wc_holiday.h"
#include "wc_i18n.h"
#include "wc_portal_util.h"
#include "wc_settings.h"
#include "wc_time.h"
#include "wc_vectors.h"
#include "wc_wifi_list.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failures;

#define CHECK(cond)                                                           \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            s_failures++;                                                     \
        }                                                                     \
    } while (0)

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

static bool has_holiday(int region, int y, int m, int d, const char *name)
{
    wc_holidays_t h;
    wc_holidays_on(region, y, m, d, &h);
    for (size_t i = 0; i < h.count; i++) {
        if (strcmp(h.names[i], name) == 0) return true;
    }
    return false;
}

static void test_civil(void)
{
    CHECK(wc_days_from_civil(1970, 1, 1) == 0);
    CHECK(wc_days_from_civil(2000, 3, 1) == 11017);
    for (int64_t days = -1000; days < 60000; days += 7) {
        int y, m, d;
        wc_civil_from_days(days, &y, &m, &d);
        CHECK(wc_days_from_civil(y, m, d) == days);
    }
    CHECK(wc_weekday(2026, 12, 29) == 2);  // Tuesday
    CHECK(wc_weekday(1970, 1, 1) == 4);
    CHECK(wc_days_in_month(2024, 2) == 29);
    CHECK(wc_days_in_month(2100, 2) == 28);
    CHECK(wc_nth_weekday(2026, 3, 0, -1) == 29);  // last Sunday of March 2026
    CHECK(wc_nth_weekday(2026, 3, 0, 2) == 8);    // second Sunday of March 2026
    CHECK(wc_nth_weekday(2026, 10, 1, -1) == 26); // last Monday of October 2026

    wc_civil_t c;
    wc_civil_from_seconds(-1, &c);
    CHECK(c.year == 1969 && c.month == 12 && c.day == 31 && c.hour == 23 &&
          c.minute == 59 && c.second == 59 && c.weekday == 3);

    char buf[16];
    wc_format_offset(480, buf, sizeof(buf));
    CHECK(strcmp(buf, "UTC+8") == 0);
    wc_format_offset(330, buf, sizeof(buf));
    CHECK(strcmp(buf, "UTC+5:30") == 0);
    wc_format_offset(-180, buf, sizeof(buf));
    CHECK(strcmp(buf, "UTC-3") == 0);
    wc_format_offset(0, buf, sizeof(buf));
    CHECK(strcmp(buf, "UTC+0") == 0);
    wc_format_offset_short(480, buf, sizeof(buf));
    CHECK(strcmp(buf, "+8") == 0);
    wc_format_offset_short(0, buf, sizeof(buf));
    CHECK(strcmp(buf, "+0") == 0);
    wc_format_offset_short(330, buf, sizeof(buf));
    CHECK(strcmp(buf, "+5:30") == 0);
    wc_format_offset_short(-180, buf, sizeof(buf));
    CHECK(strcmp(buf, "-3") == 0);
    CHECK(strcmp(wc_weekday_name(2), "周二") == 0);
}

static void test_zones(void)
{
    for (int i = 0; i < WC_ZONE_COUNT; i++) {
        CHECK(wc_zone_get(i) != NULL);
        CHECK(wc_zone_get(i)->name[0] != '\0');
    }
    CHECK(wc_zone_get(-1) == NULL);
    CHECK(wc_zone_get(WC_ZONE_COUNT) == NULL);

    size_t failures = 0;
    for (size_t i = 0; i < COUNT_OF(TZ_VECS); i++) {
        const tz_vec_t *v = &TZ_VECS[i];
        const int off = wc_zone_offset_min(v->zone, v->utc, NULL);
        if (off != v->offset_min) {
            if (failures++ < 10) {
                fprintf(stderr, "zone %d utc %lld: got %d want %d\n", v->zone,
                        (long long)v->utc, off, v->offset_min);
            }
        }
    }
    CHECK(failures == 0);

    // 2026-12-29 12:00 UTC: Dublin 12:00 Tue, Beijing 20:00 Tue.
    const int64_t t = wc_days_from_civil(2026, 12, 29) * 86400 + 12 * 3600;
    wc_civil_t c;
    int off;
    bool dst;
    CHECK(wc_zone_local(WC_ZONE_IRELAND, t, &c, &off, &dst));
    CHECK(c.hour == 12 && c.minute == 0 && c.weekday == 2 && off == 0 && !dst);
    CHECK(wc_zone_local(WC_ZONE_BEIJING, t, &c, &off, &dst));
    CHECK(c.hour == 20 && c.day == 29 && off == 480 && !dst);
    // Midsummer: Dublin on Irish Standard Time (UTC+1).
    const int64_t s = wc_days_from_civil(2026, 7, 1) * 86400;
    CHECK(wc_zone_offset_min(WC_ZONE_IRELAND, s, &dst) == 60 && dst);
    CHECK(!wc_zone_local(WC_ZONE_COUNT, s, &c, NULL, NULL));
}

static void test_lunar(void)
{
    size_t failures = 0;
    for (size_t i = 0; i < COUNT_OF(LUNAR_VECS); i++) {
        const lunar_vec_t *v = &LUNAR_VECS[i];
        wc_lunar_date_t ld;
        const bool ok = wc_lunar_from_solar(v->y, v->m, v->d, &ld);
        if (!ok || ld.year != v->ly || ld.month != v->lm || ld.day != v->ld ||
            ld.leap != (v->leap != 0)) {
            if (failures++ < 10) {
                fprintf(stderr, "lunar %d-%d-%d mismatch\n", v->y, v->m, v->d);
            }
        }
    }
    CHECK(failures == 0);
    for (size_t i = 0; i < COUNT_OF(SPRING_FESTIVAL_VECS); i++) {
        const date_vec_t *v = &SPRING_FESTIVAL_VECS[i];
        CHECK(has_holiday(WC_REGION_CN, v->y, v->m, v->d, "春节"));
        int py, pm, pd;
        wc_civil_from_days(wc_days_from_civil(v->y, v->m, v->d) - 1, &py, &pm, &pd);
        if (py >= 2000) CHECK(has_holiday(WC_REGION_CN, py, pm, pd, "除夕"));
    }
    wc_lunar_date_t ld;
    CHECK(!wc_lunar_from_solar(1999, 12, 31, &ld));
    CHECK(!wc_lunar_from_solar(2101, 1, 1, &ld));
    CHECK(!wc_lunar_from_solar(2026, 2, 30, &ld));
    CHECK(wc_lunar_from_solar(2100, 12, 31, &ld));

    char buf[32];
    CHECK(wc_lunar_from_solar(2026, 12, 29, &ld));
    wc_lunar_format(&ld, buf, sizeof(buf));
    CHECK(strcmp(buf, "冬月廿一") == 0);
    CHECK(wc_lunar_from_solar(2025, 7, 25, &ld));  // 2025 has a leap sixth month
    wc_lunar_format(&ld, buf, sizeof(buf));
    CHECK(strcmp(buf, "闰六月初一") == 0);
    const wc_lunar_date_t samples[] = {
        { 2026, 1, 10, false }, { 2026, 12, 20, false }, { 2026, 3, 30, false },
        { 2026, 9, 15, false },
    };
    const char *expect[] = { "正月初十", "腊月二十", "三月三十", "九月十五" };
    for (size_t i = 0; i < COUNT_OF(samples); i++) {
        wc_lunar_format(&samples[i], buf, sizeof(buf));
        CHECK(strcmp(buf, expect[i]) == 0);
    }
}

static void test_china_holidays(void)
{
    CHECK(has_holiday(WC_REGION_CN, 2026, 1, 1, "元旦"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 2, 17, "春节"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 2, 16, "除夕"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 3, 3, "元宵节"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 4, 5, "清明节"));
    CHECK(has_holiday(WC_REGION_CN, 2025, 4, 4, "清明节"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 6, 19, "端午节"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 9, 25, "中秋节"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 10, 1, "国庆节"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 12, 22, "冬至"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 5, 10, "母亲节"));
    CHECK(has_holiday(WC_REGION_CN, 2026, 6, 21, "父亲节"));
    // 2025-10-06 is Mid-Autumn; 2020-10-01 is both National Day and Mid-Autumn.
    CHECK(has_holiday(WC_REGION_CN, 2025, 10, 6, "中秋节"));
    CHECK(has_holiday(WC_REGION_CN, 2020, 10, 1, "国庆节"));
    CHECK(has_holiday(WC_REGION_CN, 2020, 10, 1, "中秋节"));

    wc_holidays_t h;
    wc_holidays_on(WC_REGION_CN, 2026, 12, 29, &h);
    CHECK(h.count == 0 && !h.is_public);
    wc_holidays_on(WC_REGION_CN, 2026, 10, 1, &h);
    CHECK(h.is_public);
    wc_holidays_on(WC_REGION_NONE, 2026, 12, 25, &h);
    CHECK(h.count == 0);
    wc_holidays_on(WC_REGION_CN, 2026, 13, 1, &h);
    CHECK(h.count == 0);
}

static bool ie_public_vec(int y, int m, int d)
{
    for (size_t i = 0; i < COUNT_OF(IE_PUBLIC_VECS); i++) {
        if (IE_PUBLIC_VECS[i].y == y && IE_PUBLIC_VECS[i].m == m && IE_PUBLIC_VECS[i].d == d) {
            return true;
        }
    }
    return false;
}

static void test_ireland_holidays(void)
{
    int em, ed;
    wc_easter(2026, &em, &ed);
    CHECK(em == 4 && ed == 5);
    wc_easter(2027, &em, &ed);
    CHECK(em == 3 && ed == 28);

    size_t mismatches = 0;
    for (int y = 2024; y <= 2100; y++) {
        for (int m = 1; m <= 12; m++) {
            for (int d = 1; d <= wc_days_in_month(y, m); d++) {
                wc_holidays_t h;
                wc_holidays_on(WC_REGION_IE, y, m, d, &h);
                if (h.is_public != ie_public_vec(y, m, d)) {
                    if (mismatches++ < 10) {
                        fprintf(stderr, "IE public mismatch %d-%02d-%02d\n", y, m, d);
                    }
                }
            }
        }
    }
    CHECK(mismatches == 0);

    CHECK(has_holiday(WC_REGION_IE, 2026, 3, 17, "圣帕特里克节"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 2, 1, "圣布里吉德节"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 2, 2, "圣布里吉德节假期"));
    CHECK(has_holiday(WC_REGION_IE, 2030, 2, 1, "圣布里吉德节"));  // Friday
    CHECK(has_holiday(WC_REGION_IE, 2026, 3, 15, "母亲节"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 4, 3, "耶稣受难日"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 4, 5, "复活节"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 4, 6, "复活节星期一"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 10, 31, "万圣节前夜"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 12, 25, "圣诞节"));
    CHECK(has_holiday(WC_REGION_IE, 2026, 12, 26, "圣斯蒂芬节"));
    wc_holidays_t h;
    wc_holidays_on(WC_REGION_IE, 2026, 12, 29, &h);
    CHECK(h.count == 0);
}

static void test_config(void)
{
    wc_config_t cfg;
    wc_config_default(&cfg);
    CHECK(cfg.count == 2);
    CHECK(cfg.zones[0] == WC_ZONE_IRELAND && cfg.zones[1] == WC_ZONE_BEIJING);
    CHECK(!wc_config_sanitize(&cfg));
    cfg.count = 3;
    cfg.zones[2] = 200;
    cfg.brightness = 9;
    CHECK(wc_config_sanitize(&cfg));
    CHECK(cfg.count == 2 && cfg.zones[2] < WC_ZONE_COUNT && cfg.brightness == 0);
    cfg.version = 99;
    CHECK(wc_config_sanitize(&cfg));
    CHECK(cfg.version == WC_CONFIG_VERSION);
    CHECK(wc_brightness_percent(0) == 100);
    CHECK(wc_brightness_percent(-1) == 100);
    CHECK(wc_brightness_percent(3) == 15);
}

static void test_next_holiday(void)
{
    int days = 0;
    const char *name = NULL;
    CHECK(wc_next_holiday(WC_REGION_CN, 2026, 12, 29, 366, WC_LANG_ZH, &days, &name));
    CHECK(days == 3 && strcmp(name, "元旦") == 0);
    CHECK(wc_next_holiday(WC_REGION_IE, 2026, 12, 29, 366, WC_LANG_ZH, &days, &name));
    CHECK(days == 2 && strcmp(name, "新年前夜") == 0);
    CHECK(wc_next_holiday(WC_REGION_IE, 2026, 12, 30, 366, WC_LANG_ZH, &days, &name));
    CHECK(days == 1 && strcmp(name, "新年前夜") == 0);
    // The day itself is not counted: from Christmas the next one is St Stephen's Day.
    CHECK(wc_next_holiday(WC_REGION_IE, 2026, 12, 25, 366, WC_LANG_ZH, &days, &name));
    CHECK(days == 1 && strcmp(name, "圣斯蒂芬节") == 0);
    // Lunar holidays: 小年 2027-01-30 (腊月廿三), 除夕 2027-02-05 (腊月廿九).
    CHECK(wc_next_holiday(WC_REGION_CN, 2027, 1, 20, 366, WC_LANG_ZH, &days, &name));
    CHECK(days == 10 && strcmp(name, "小年") == 0);
    CHECK(wc_next_holiday(WC_REGION_CN, 2027, 1, 30, 366, WC_LANG_ZH, &days, &name));
    CHECK(days == 6 && strcmp(name, "除夕") == 0);
    CHECK(!wc_next_holiday(WC_REGION_NONE, 2026, 12, 29, 366, WC_LANG_ZH, &days, &name));
    CHECK(!wc_next_holiday(WC_REGION_IE, 2026, 12, 29, 1, WC_LANG_ZH, &days, &name));
    CHECK(!wc_next_holiday(WC_REGION_IE, 2026, 2, 30, 366, WC_LANG_ZH, &days, &name));
}

static void test_settings(void)
{
    wc_config_t cfg;
    wc_config_default(&cfg);
    wc_settings_t s;
    wc_settings_begin(&s, &cfg);
    CHECK(s.selected == WC_ITEM_ZONE1);

    // Navigation wraps in both directions.
    CHECK(wc_settings_key(&s, WC_KEY_UP) == WC_SET_REDRAW);
    CHECK(s.selected == WC_ITEM_BACK);
    CHECK(wc_settings_key(&s, WC_KEY_DOWN) == WC_SET_REDRAW);
    CHECK(s.selected == WC_ITEM_ZONE1);
    wc_settings_key(&s, WC_KEY_DOWN);
    CHECK(s.selected == WC_ITEM_ZONE2);

    // Edit zone 2: DOWN advances, UP goes back and wraps; the cursor stays put.
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_REDRAW && s.editing);
    const uint8_t before = s.cfg.zones[1];
    wc_settings_key(&s, WC_KEY_DOWN);
    CHECK(s.cfg.zones[1] == (before + 1) % WC_ZONE_COUNT);
    wc_settings_key(&s, WC_KEY_UP);
    wc_settings_key(&s, WC_KEY_UP);
    CHECK(s.cfg.zones[1] == (before + WC_ZONE_COUNT - 1) % WC_ZONE_COUNT);
    CHECK(s.selected == WC_ITEM_ZONE2);
    wc_settings_key(&s, WC_KEY_OK);
    CHECK(!s.editing);
    s.cfg.zones[0] = 0;
    s.selected = WC_ITEM_ZONE1;
    wc_settings_key(&s, WC_KEY_OK);
    wc_settings_key(&s, WC_KEY_UP);
    CHECK(s.cfg.zones[0] == WC_ZONE_COUNT - 1);
    wc_settings_key(&s, WC_KEY_OK);

    // Provisioning and the saved-networks page.
    s.selected = WC_ITEM_PROVISION;
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_PROVISION);
    wc_settings_key(&s, WC_KEY_DOWN);
    CHECK(s.selected == WC_ITEM_WIFI);
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_WIFI_PAGE);

    // Exit by the back item or a long press, even while editing.
    s.selected = WC_ITEM_BACK;
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_EXIT);
    s.selected = WC_ITEM_ZONE1;
    wc_settings_key(&s, WC_KEY_OK);
    CHECK(s.editing);
    CHECK(wc_settings_key(&s, WC_KEY_OK_LONG) == WC_SET_EXIT && !s.editing);

    // A configuration saved by the three-zone firmware is reduced to two zones.
    cfg.count = 3;
    wc_settings_begin(&s, &cfg);
    CHECK(s.cfg.count == WC_CLOCK_ZONES);
}

static void test_chime(void)
{
    CHECK(wc_chime_quiet_hour(22) && wc_chime_quiet_hour(23) && wc_chime_quiet_hour(0));
    CHECK(wc_chime_quiet_hour(6) && !wc_chime_quiet_hour(7) && !wc_chime_quiet_hour(21));

    // 2026-12-29 is winter: Dublin = UTC, Beijing = UTC+8.
    const int64_t day = wc_days_from_civil(2026, 12, 29) * 86400;
    wc_chime_state_t st;
    wc_chime_init(&st);
    CHECK(wc_chime_due(&st, day + 10 * 3600 + 5, WC_ZONE_IRELAND, true));    // 10:00:05
    CHECK(!wc_chime_due(&st, day + 10 * 3600 + 30, WC_ZONE_IRELAND, true));  // once per hour
    CHECK(!wc_chime_due(&st, day + 10 * 3600 + 1800, WC_ZONE_IRELAND, true));
    CHECK(wc_chime_due(&st, day + 11 * 3600, WC_ZONE_IRELAND, true));
    // First check late in the hour (e.g. after boot or a time sync): no chime.
    wc_chime_init(&st);
    CHECK(!wc_chime_due(&st, day + 12 * 3600 + 61, WC_ZONE_IRELAND, true));
    CHECK(wc_chime_due(&st, day + 13 * 3600 + 2, WC_ZONE_IRELAND, true));
    // Disabled: the hour is consumed but nothing rings.
    CHECK(!wc_chime_due(&st, day + 14 * 3600, WC_ZONE_IRELAND, false));
    // Quiet hours follow zone 1: 22:00 Dublin is quiet; 22:00 UTC is 06:00 Beijing (quiet).
    wc_chime_init(&st);
    CHECK(!wc_chime_due(&st, day + 22 * 3600, WC_ZONE_IRELAND, true));
    wc_chime_init(&st);
    CHECK(!wc_chime_due(&st, day + 22 * 3600, WC_ZONE_BEIJING, true));
    // 23:00 UTC = 07:00 next day in Beijing: rings; Dublin 23:00 is quiet.
    wc_chime_init(&st);
    CHECK(wc_chime_due(&st, day + 23 * 3600, WC_ZONE_BEIJING, true));
    wc_chime_init(&st);
    CHECK(!wc_chime_due(&st, day + 23 * 3600, WC_ZONE_IRELAND, true));
    // Half-hour zone: New Delhi's hour starts at :30 UTC.
    wc_chime_init(&st);
    CHECK(wc_chime_due(&st, day + 4 * 3600 + 1800, WC_ZONE_NEW_DELHI, true));  // 10:00 IST
    wc_chime_init(&st);
    CHECK(!wc_chime_due(&st, day + 5 * 3600, WC_ZONE_NEW_DELHI, true));        // 10:30 IST

    // Tone: 150 ms at 16 kHz, fades from and back to silence, bounded amplitude.
    wc_tone_t tone;
    wc_tone_begin(&tone, WC_CHIME_HZ, WC_CHIME_RATE, WC_CHIME_BEEP_MS, 16000);
    int16_t buf[240];
    size_t total = 0;
    int16_t first = 1, last = 1, peak = 0;
    size_t n;
    while ((n = wc_tone_fill(&tone, buf, 240)) > 0) {
        if (total == 0) first = buf[0];
        for (size_t i = 0; i < n; i++) {
            const int16_t a = buf[i] < 0 ? (int16_t)-buf[i] : buf[i];
            if (a > peak) peak = a;
        }
        last = buf[n - 1];
        total += n;
    }
    CHECK(total == (size_t)WC_CHIME_RATE * WC_CHIME_BEEP_MS / 1000);
    CHECK(first == 0 && last > -200 && last < 200);
    CHECK(peak > 15000 && peak <= 16000);
    wc_tone_begin(&tone, 0, WC_CHIME_RATE, 100, 16000);
    CHECK(wc_tone_fill(&tone, buf, 240) == 0);
}

static void test_config_blob(void)
{
    // Version 1 (6 bytes, three-zone firmware) migrates with the chime on.
    const uint8_t v1[6] = { 1, 3, WC_ZONE_TOKYO, WC_ZONE_PARIS, WC_ZONE_UTC, 2 };
    wc_config_t cfg;
    CHECK(wc_config_from_blob(v1, sizeof(v1), &cfg));
    CHECK(cfg.version == WC_CONFIG_VERSION && cfg.count == WC_CLOCK_ZONES);
    CHECK(cfg.zones[0] == WC_ZONE_TOKYO && cfg.zones[1] == WC_ZONE_PARIS);
    CHECK(cfg.brightness == 2 && cfg.chime == 1);

    wc_config_t def;
    wc_config_default(&def);
    def.chime = 0;
    CHECK(wc_config_from_blob(&def, sizeof(def), &cfg));
    CHECK(cfg.chime == 0 && cfg.zones[0] == WC_ZONE_IRELAND);

    // Version 2 (7 bytes, with chime) migrates to Chinese and keeps the chime choice.
    const uint8_t v2[7] = { 2, 2, WC_ZONE_LONDON, WC_ZONE_BEIJING, WC_ZONE_TOKYO, 1, 0 };
    CHECK(wc_config_from_blob(v2, sizeof(v2), &cfg));
    CHECK(cfg.version == WC_CONFIG_VERSION && cfg.chime == 0 && cfg.language == WC_DEFAULT_LANG);
    CHECK(cfg.zones[0] == WC_ZONE_LONDON && cfg.brightness == 1);
    // Version 3 keeps the language; an out-of-range language is repaired.
    def.language = WC_LANG_EN;
    CHECK(wc_config_from_blob(&def, sizeof(def), &cfg) && cfg.language == WC_LANG_EN);
    def.language = 9;
    CHECK(wc_config_from_blob(&def, sizeof(def), &cfg) && cfg.language == WC_DEFAULT_LANG);
    const uint8_t v2_short[6] = { 2, 2, 0, 0, 0, 0 };
    CHECK(!wc_config_from_blob(v2_short, sizeof(v2_short), &cfg));

    const uint8_t bad_version[7] = { 9, 2, 0, 0, 0, 0, 1 };
    CHECK(!wc_config_from_blob(bad_version, sizeof(bad_version), &cfg));
    CHECK(!wc_config_from_blob(v1, 5, &cfg));
    CHECK(!wc_config_from_blob(NULL, 6, &cfg));

    // Toggling the chime item asks for a preview when switched on.
    wc_settings_t s;
    wc_config_default(&def);
    wc_settings_begin(&s, &def);
    s.selected = WC_ITEM_CHIME;
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_REDRAW && s.cfg.chime == 0);
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_CHIME_TEST && s.cfg.chime == 1);

    // The language item toggles Chinese <-> English, starting from the build default.
    CHECK(s.cfg.language == WC_DEFAULT_LANG);
    wc_settings_key(&s, WC_KEY_DOWN);
    CHECK(s.selected == WC_ITEM_LANGUAGE);
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_LANGUAGE && s.cfg.language != WC_DEFAULT_LANG);
    CHECK(wc_settings_key(&s, WC_KEY_OK) == WC_SET_LANGUAGE && s.cfg.language == WC_DEFAULT_LANG);
}

static void test_wifi_list(void)
{
    wc_wifi_list_t l;
    wc_wifi_list_init(&l);
    CHECK(l.count == 0 && wc_wifi_list_find(&l, "a") == -1);
    CHECK(!wc_wifi_list_promote(&l, "", "x"));
    CHECK(wc_wifi_list_promote(&l, "home", "p1"));
    CHECK(wc_wifi_list_promote(&l, "phone", "p2"));
    CHECK(l.count == 2 && strcmp(l.items[0].ssid, "phone") == 0);
    // Re-promoting moves to the front and updates the password.
    CHECK(wc_wifi_list_promote(&l, "home", "p1new"));
    CHECK(strcmp(l.items[0].ssid, "home") == 0 && strcmp(l.items[0].password, "p1new") == 0);
    CHECK(strcmp(l.items[1].ssid, "phone") == 0);
    CHECK(!wc_wifi_list_promote(&l, "home", "p1new"));  // unchanged: no NVS write
    // Full list drops the oldest.
    wc_wifi_list_promote(&l, "office", "p3");
    wc_wifi_list_promote(&l, "cafe", "p4");
    CHECK(l.count == 3);
    CHECK(strcmp(l.items[0].ssid, "cafe") == 0 && wc_wifi_list_find(&l, "phone") == -1);
    CHECK(wc_wifi_list_find(&l, "home") == 2);
    // 32-byte SSID and 64-byte password fit exactly; longer input is cut.
    char ssid[40], pass[70];
    memset(ssid, 'S', sizeof(ssid)); ssid[39] = '\0';
    memset(pass, 'P', sizeof(pass)); pass[69] = '\0';
    wc_wifi_list_promote(&l, ssid, pass);
    CHECK(strlen(l.items[0].ssid) == WC_SSID_MAX && strlen(l.items[0].password) == WC_PASSWORD_MAX);
    // Remove keeps order.
    CHECK(wc_wifi_list_remove(&l, 0));
    CHECK(l.count == 2 && strcmp(l.items[0].ssid, "cafe") == 0);
    CHECK(!wc_wifi_list_remove(&l, 5));
    // Sanitize repairs a damaged blob and rejects an unknown version.
    l.count = 9;
    CHECK(wc_wifi_list_sanitize(&l) && l.count == 2);
    l.version = 7;
    CHECK(!wc_wifi_list_sanitize(&l));

    // Pick: highest-priority visible network that has not failed.
    wc_wifi_entry_t c[3] = { { "home", "" }, { "phone", "" }, { "office", "" } };
    const char *seen[] = { "neighbour", "office", "phone" };
    CHECK(wc_wifi_pick(c, 3, seen, 3, 0) == 1);
    CHECK(wc_wifi_pick(c, 3, seen, 3, 1u << 1) == 2);
    CHECK(wc_wifi_pick(c, 3, seen, 3, (1u << 1) | (1u << 2)) == -1);
    CHECK(wc_wifi_pick(c, 3, seen, 1, 0) == -1);
    CHECK(wc_wifi_pick(c, 0, seen, 3, 0) == -1);

    char out[24];
    wc_ssid_display("HomeWiFi-2G", 16, out, sizeof(out));
    CHECK(strcmp(out, "HomeWiFi-2G") == 0);
    wc_ssid_display("\xe5\xae\xb6WiFi", 16, out, sizeof(out));  // UTF-8 "家" -> 3 x '?'
    CHECK(strcmp(out, "???WiFi") == 0);
    wc_ssid_display("ABCDEFGHIJKLMNOPQRST", 10, out, sizeof(out));
    CHECK(strcmp(out, "ABCDEFGH..") == 0);
}

static void test_wifi_page(void)
{
    CHECK(wc_wifi_needs_setup(0, false));
    CHECK(!wc_wifi_needs_setup(1, false));
    CHECK(!wc_wifi_needs_setup(0, true));

    wc_wifi_page_t p;
    wc_wifi_page_begin(&p);
    int idx = -1;
    // Two networks: rows 0, 1 = networks, 2 = clear all, 3 = back.
    CHECK(wc_wifi_page_rows(2) == 4);
    CHECK(wc_wifi_page_key(&p, 2, WC_KEY_UP, &idx) == WC_WP_REDRAW && p.selected == 3);
    CHECK(wc_wifi_page_key(&p, 2, WC_KEY_OK, &idx) == WC_WP_BACK);
    p.selected = 1;
    CHECK(wc_wifi_page_key(&p, 2, WC_KEY_OK, &idx) == WC_WP_REDRAW && p.confirm);
    CHECK(wc_wifi_page_key(&p, 2, WC_KEY_DOWN, &idx) == WC_WP_REDRAW && !p.confirm);
    p.selected = 1;
    wc_wifi_page_key(&p, 2, WC_KEY_OK, &idx);
    CHECK(wc_wifi_page_key(&p, 2, WC_KEY_OK, &idx) == WC_WP_FORGET && idx == 1);
    CHECK(p.selected == 0);  // stays on the remaining network
    // Clear all needs confirmation too.
    p.selected = 2;
    CHECK(wc_wifi_page_key(&p, 1, WC_KEY_OK, &idx) == WC_WP_BACK);  // count 1: row 2 = back
    wc_wifi_page_begin(&p);
    p.selected = 1;
    CHECK(wc_wifi_page_key(&p, 1, WC_KEY_OK, &idx) == WC_WP_REDRAW && p.confirm);
    CHECK(wc_wifi_page_key(&p, 1, WC_KEY_OK, &idx) == WC_WP_FORGET_ALL);
    // Empty list: "clear all" does nothing, long press goes back.
    wc_wifi_page_begin(&p);
    CHECK(wc_wifi_page_key(&p, 0, WC_KEY_OK, &idx) == WC_WP_NONE);
    CHECK(wc_wifi_page_key(&p, 0, WC_KEY_OK_LONG, &idx) == WC_WP_BACK);
}

static void test_portal_util(void)
{
    char v[70];
    // Form decoding: '+', %XX, missing keys, prefix keys and overflow.
    CHECK(wc_form_get("ssid=My+Home%21&password=p%40ss%3D1", "ssid", v, sizeof(v)));
    CHECK(strcmp(v, "My Home!") == 0);
    CHECK(wc_form_get("ssid=My+Home%21&password=p%40ss%3D1", "password", v, sizeof(v)));
    CHECK(strcmp(v, "p@ss=1") == 0);
    CHECK(wc_form_get("xssid=a&ssid=b", "ssid", v, sizeof(v)) && strcmp(v, "b") == 0);
    CHECK(wc_form_get("ssid=&password=x", "ssid", v, sizeof(v)) && v[0] == '\0');
    CHECK(wc_form_get("ssid=%E5%AE%B6", "ssid", v, sizeof(v)) && strcmp(v, "\xe5\xae\xb6") == 0);
    CHECK(!wc_form_get("password=x", "ssid", v, sizeof(v)));
    CHECK(!wc_form_get("ssid=%G1", "ssid", v, sizeof(v)));
    CHECK(!wc_form_get("ssid=%4", "ssid", v, sizeof(v)));
    char small[4];
    CHECK(!wc_form_get("ssid=abcd", "ssid", small, sizeof(small)) && small[0] == '\0');
    CHECK(wc_form_get("ssid=abc", "ssid", small, sizeof(small)) && strcmp(small, "abc") == 0);

    // Wi-Fi QR payload with escaping.
    char qr[96];
    CHECK(wc_wifi_qr_text("WorldClock-42B8", "12345678", qr, sizeof(qr)));
    CHECK(strcmp(qr, "WIFI:T:WPA;S:WorldClock-42B8;P:12345678;;") == 0);
    CHECK(wc_wifi_qr_text("a;b", "p:\"q\\", qr, sizeof(qr)));
    CHECK(strcmp(qr, "WIFI:T:WPA;S:a\\;b;P:p\\:\\\"q\\\\;;") == 0);
    CHECK(wc_wifi_qr_text("open", "", qr, sizeof(qr)));
    CHECK(strcmp(qr, "WIFI:T:nopass;S:open;;") == 0);
    CHECK(!wc_wifi_qr_text("WorldClock-42B8", "12345678", qr, 20) && qr[0] == '\0');

    // JSON escaping.
    char js[32];
    CHECK(wc_json_escape("a\"b\\c", js, sizeof(js)) == 7 && strcmp(js, "a\\\"b\\\\c") == 0);
    CHECK(wc_json_escape("t\tx", js, sizeof(js)) && strcmp(js, "t\\u0009x") == 0);
    CHECK(wc_json_escape("\xe5\xae\xb6", js, sizeof(js)) == 3);  // UTF-8 kept
    CHECK(wc_json_escape("abcdefgh", js, 5) == 0 && js[0] == '\0');

    // The fixed setup hotspot: WPA2 needs 8..63 characters; the QR joins it.
    CHECK(strlen(WC_AP_PASSWORD) >= 8 && strlen(WC_AP_PASSWORD) <= 63);
    CHECK(strlen(WC_AP_SSID) > 0 && strlen(WC_AP_SSID) <= 32);
    CHECK(wc_wifi_qr_text(WC_AP_SSID, WC_AP_PASSWORD, qr, sizeof(qr)));
    CHECK(strcmp(qr, "WIFI:T:WPA;S:WorldClock;P:12345678;;") == 0);

    // DNS: an A query for "a.com" gets 192.168.4.1; AAAA gets an empty answer.
    const uint8_t ip[4] = { 192, 168, 4, 1 };
    const uint8_t q[] = { 0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0,
                          1, 'a', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1 };
    uint8_t r[64];
    const size_t n = wc_dns_reply(q, sizeof(q), ip, r, sizeof(r));
    CHECK(n == sizeof(q) + 16);
    CHECK(r[0] == 0x12 && r[1] == 0x34 && r[2] == 0x85 && r[3] == 0x00);
    CHECK(r[5] == 1 && r[7] == 1);
    CHECK(r[sizeof(q)] == 0xC0 && r[sizeof(q) + 1] == 0x0C);
    CHECK(memcmp(r + n - 4, ip, 4) == 0);
    uint8_t q6[sizeof(q)];
    memcpy(q6, q, sizeof(q));
    q6[sizeof(q) - 3] = 28;  // AAAA
    CHECK(wc_dns_reply(q6, sizeof(q6), ip, r, sizeof(r)) == sizeof(q6) && r[7] == 0);
    // Ignored: responses, truncated packets, compressed names, multiple questions.
    uint8_t bad[sizeof(q)];
    memcpy(bad, q, sizeof(q)); bad[2] |= 0x80;
    CHECK(wc_dns_reply(bad, sizeof(bad), ip, r, sizeof(r)) == 0);
    CHECK(wc_dns_reply(q, 15, ip, r, sizeof(r)) == 0);
    memcpy(bad, q, sizeof(q)); bad[12] = 0xC0;
    CHECK(wc_dns_reply(bad, sizeof(bad), ip, r, sizeof(r)) == 0);
    memcpy(bad, q, sizeof(q)); bad[5] = 2;
    CHECK(wc_dns_reply(bad, sizeof(bad), ip, r, sizeof(r)) == 0);
    memcpy(bad, q, sizeof(q)); bad[12] = 60;  // label runs past the end
    CHECK(wc_dns_reply(bad, sizeof(bad), ip, r, sizeof(r)) == 0);
    CHECK(wc_dns_reply(q, sizeof(q), ip, r, 20) == 0);  // no room for the answer
}

static bool ascii_text(const char *t)
{
    for (; *t; t++) {
        const unsigned char c = (unsigned char)*t;
        if (c != '\n' && (c < 0x20 || c > 0x7e)) return false;
    }
    return true;
}

// Sequence of printf conversions, e.g. "%s%d" for "%s in %d days".
static void conversions(const char *fmt, char *out, size_t cap)
{
    size_t o = 0;
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') continue;
        p++;
        if (*p == '\0') break;
        if (*p == '%') continue;
        while (*p && strchr("0123456789.-+ #l", *p)) p++;
        if (o + 3 < cap) {
            out[o++] = '%';
            out[o++] = *p;
        }
    }
    out[o] = '\0';
}

static void test_i18n(void)
{
    for (int id = 0; id < S_COUNT; id++) {
        const char *zh = wc_tr_lang((wc_str_t)id, WC_LANG_ZH);
        const char *en = wc_tr_lang((wc_str_t)id, WC_LANG_EN);
        CHECK(zh && zh[0] != '\0' && en && en[0] != '\0');
        if (!ascii_text(en)) fprintf(stderr, "non-ASCII English text, id %d\n", id);
        CHECK(ascii_text(en));
        char a[16], b[16];
        conversions(zh, a, sizeof(a));
        conversions(en, b, sizeof(b));
        if (strcmp(a, b) != 0) fprintf(stderr, "format mismatch, id %d: %s vs %s\n", id, a, b);
        CHECK(strcmp(a, b) == 0);
    }
    CHECK(wc_tr_lang(S_COUNT, WC_LANG_EN)[0] == '\0');
    wc_i18n_set(WC_LANG_EN);
    CHECK(wc_i18n_lang() == WC_LANG_EN && strcmp(wc_tr(S_BACK), "Back") == 0);
    wc_i18n_set(7);
    CHECK(wc_i18n_lang() == WC_LANG_ZH && strcmp(wc_tr(S_BACK), "返回") == 0);
    // Each language names itself on the language item.
    CHECK(strcmp(wc_tr_lang(S_LANG_NAME, WC_LANG_ZH), "中文") == 0);
    CHECK(strcmp(wc_tr_lang(S_LANG_NAME, WC_LANG_EN), "English") == 0);

    // Zone names, weekdays, holidays and lunar dates in English.
    for (int z = 0; z < WC_ZONE_COUNT; z++) {
        CHECK(wc_zone_name(z, WC_LANG_EN)[0] != '\0' && ascii_text(wc_zone_name(z, WC_LANG_EN)));
        CHECK(strcmp(wc_zone_name(z, WC_LANG_ZH), wc_zone_get(z)->name) == 0);
    }
    CHECK(strcmp(wc_zone_name(WC_ZONE_IRELAND, WC_LANG_EN), "Ireland") == 0);
    CHECK(wc_zone_name(-1, WC_LANG_EN)[0] == '\0');
    CHECK(strcmp(wc_weekday_name_lang(2, WC_LANG_EN), "Tue") == 0);
    CHECK(strcmp(wc_weekday_name_lang(2, WC_LANG_ZH), "周二") == 0);
    CHECK(wc_weekday_name_lang(9, WC_LANG_EN)[0] == '\0');
    size_t seen = 0;
    for (int region = WC_REGION_CN; region <= WC_REGION_IE; region++) {
        for (int y = 2026; y <= 2027; y++) {
            for (int m = 1; m <= 12; m++) {
                for (int d = 1; d <= wc_days_in_month(y, m); d++) {
                    wc_holidays_t h;
                    wc_holidays_on(region, y, m, d, &h);
                    for (size_t i = 0; i < h.count; i++) {
                        CHECK(h.names_en[i] && h.names_en[i][0] && ascii_text(h.names_en[i]));
                        seen++;
                    }
                }
            }
        }
    }
    CHECK(seen > 50);
    int days = 0;
    const char *name = NULL;
    CHECK(wc_next_holiday(WC_REGION_IE, 2026, 12, 29, 366, WC_LANG_EN, &days, &name));
    CHECK(days == 2 && strcmp(name, "New Year's Eve") == 0);
    CHECK(wc_next_holiday(WC_REGION_CN, 2026, 12, 29, 366, WC_LANG_EN, &days, &name));
    CHECK(days == 3 && strcmp(name, "New Year's Day") == 0);
    wc_holidays_t h;
    wc_holidays_on(WC_REGION_IE, 2026, 3, 17, &h);
    CHECK(h.count == 1 && strcmp(h.names_en[0], "St Patrick's Day") == 0);
    char buf[32];
    wc_lunar_date_t ld = { 2026, 11, 21, false };
    wc_lunar_format_lang(&ld, WC_LANG_EN, buf, sizeof(buf));
    CHECK(strcmp(buf, "Lunar 11/21") == 0);
    ld.leap = true;
    ld.month = 6;
    ld.day = 1;
    wc_lunar_format_lang(&ld, WC_LANG_EN, buf, sizeof(buf));
    CHECK(strcmp(buf, "Lunar leap 6/1") == 0);
    wc_lunar_format_lang(&ld, WC_LANG_ZH, buf, sizeof(buf));
    CHECK(strcmp(buf, "闰六月初一") == 0);
}

static void test_layout(void)
{
    int prev_end = WC_STATUS_BAR_H;
    for (int i = 0; i < WC_CLOCK_ZONES; i++) {
        const wc_card_rect_t r = wc_card_rect(i);
        CHECK(r.h >= 128);  // name row + 58 px digits + holiday row
        CHECK(r.y >= prev_end);
        prev_end = r.y + r.h;
    }
    CHECK(prev_end <= wc_hint_y());
    CHECK(wc_hint_y() + WC_HINT_H == WC_SCREEN_H);
    CHECK(wc_card_rect(WC_CLOCK_ZONES).h == 0);
    CHECK(wc_card_rect(-1).h == 0);
}

int main(void)
{
    test_civil();
    test_zones();
    test_lunar();
    test_china_holidays();
    test_ireland_holidays();
    test_next_holiday();
    test_config();
    test_settings();
    test_chime();
    test_config_blob();
    test_wifi_list();
    test_wifi_page();
    test_portal_util();
    test_i18n();
    test_layout();
    if (s_failures) {
        fprintf(stderr, "test_world_clock: %d failure(s)\n", s_failures);
        return EXIT_FAILURE;
    }
    printf("test_world_clock: PASS\n");
    return EXIT_SUCCESS;
}
