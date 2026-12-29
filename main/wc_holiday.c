// main/wc_holiday.c -- see wc_holiday.h.
#include "wc_holiday.h"

#include "wc_holiday_data.h"
#include "wc_time.h"

#include <stdio.h>
#include <string.h>

static int lunar_month_count(const wc_lunar_year_t *y)
{
    return y->leap_month ? 13 : 12;
}

bool wc_lunar_from_solar(int y, int m, int d, wc_lunar_date_t *out)
{
    if (y < WC_SOLAR_FIRST_YEAR || y > WC_SOLAR_LAST_YEAR || m < 1 || m > 12 ||
        d < 1 || d > wc_days_in_month(y, m)) {
        return false;
    }
    const int64_t days = wc_days_from_civil(y, m, d);
    int ly = y;
    int64_t new_year = wc_days_from_civil(ly, 1, 1) +
                       WC_LUNAR_YEARS[ly - WC_LUNAR_FIRST_YEAR].new_year_doy;
    if (days < new_year) {
        ly--;
        new_year = wc_days_from_civil(ly, 1, 1) +
                   WC_LUNAR_YEARS[ly - WC_LUNAR_FIRST_YEAR].new_year_doy;
    }
    const wc_lunar_year_t *info = &WC_LUNAR_YEARS[ly - WC_LUNAR_FIRST_YEAR];
    int64_t offset = days - new_year;
    const int count = lunar_month_count(info);
    for (int i = 0; i < count; i++) {
        const int len = (info->month_bits >> i) & 1 ? 30 : 29;
        if (offset < len) {
            out->year = ly;
            out->day = (int)offset + 1;
            out->leap = false;
            if (!info->leap_month || i < info->leap_month) {
                out->month = i + 1;
            } else if (i == info->leap_month) {
                out->month = info->leap_month;
                out->leap = true;
            } else {
                out->month = i;
            }
            return true;
        }
        offset -= len;
    }
    return false;  // unreachable with a consistent table
}

void wc_lunar_format(const wc_lunar_date_t *ld, char *buf, size_t len)
{
    static const char *const MONTHS[12] = {
        "正", "二", "三", "四", "五", "六", "七", "八", "九", "十", "冬", "腊",
    };
    static const char *const DIGITS[10] = {
        "", "一", "二", "三", "四", "五", "六", "七", "八", "九",
    };
    if (!buf || len == 0) return;
    if (!ld || ld->month < 1 || ld->month > 12 || ld->day < 1 || ld->day > 30) {
        buf[0] = '\0';
        return;
    }
    char day[16];
    const int dd = ld->day;
    if (dd <= 10) {
        snprintf(day, sizeof(day), "初%s", dd == 10 ? "十" : DIGITS[dd]);
    } else if (dd < 20) {
        snprintf(day, sizeof(day), "十%s", DIGITS[dd - 10]);
    } else if (dd == 20) {
        snprintf(day, sizeof(day), "二十");
    } else if (dd < 30) {
        snprintf(day, sizeof(day), "廿%s", DIGITS[dd - 20]);
    } else {
        snprintf(day, sizeof(day), "三十");
    }
    snprintf(buf, len, "%s%s月%s", ld->leap ? "闰" : "", MONTHS[ld->month - 1], day);
}

void wc_lunar_format_lang(const wc_lunar_date_t *ld, int lang, char *buf, size_t len)
{
    if (lang != WC_LANG_EN) {
        wc_lunar_format(ld, buf, len);
        return;
    }
    if (!buf || len == 0) return;
    if (!ld || ld->month < 1 || ld->month > 12 || ld->day < 1 || ld->day > 30) {
        buf[0] = '\0';
        return;
    }
    snprintf(buf, len, "Lunar %s%d/%d", ld->leap ? "leap " : "", ld->month, ld->day);
}

void wc_easter(int y, int *month, int *day)
{
    const int a = y % 19;
    const int b = y / 100;
    const int c = y % 100;
    const int d = b / 4;
    const int e = b % 4;
    const int f = (b + 8) / 25;
    const int g = (b - f + 1) / 3;
    const int h = (19 * a + b - d - g + 15) % 30;
    const int i = c / 4;
    const int k = c % 4;
    const int l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    *month = (h + l - 7 * m + 114) / 31;
    *day = (h + l - 7 * m + 114) % 31 + 1;
}

static void add(wc_holidays_t *out, const char *name, const char *name_en, bool is_public)
{
    if (out->count >= WC_HOLIDAY_MAX) return;
    out->names_en[out->count] = name_en;
    out->names[out->count++] = name;
    if (is_public) out->is_public = true;
}

static bool is_date(int m, int d, int mm, int dd)
{
    return m == mm && d == dd;
}

static void china(int y, int m, int d, wc_holidays_t *out)
{
    wc_lunar_date_t lunar;
    wc_lunar_date_t next = { 0 };
    const bool has_lunar = wc_lunar_from_solar(y, m, d, &lunar);
    bool new_year_eve = false;
    if (has_lunar) {
        int ny, nm, nd;
        wc_civil_from_days(wc_days_from_civil(y, m, d) + 1, &ny, &nm, &nd);
        // 2100-12-31 has no next-day entry in range; it is never lunar new year's eve.
        if (wc_lunar_from_solar(ny, nm, nd, &next)) {
            new_year_eve = next.month == 1 && next.day == 1 && !next.leap;
        }
    }
    const bool lm = has_lunar && !lunar.leap;
    const int lmon = has_lunar ? lunar.month : 0;
    const int lday = has_lunar ? lunar.day : 0;
    int qingming = 0;
    int dongzhi = 0;
    if (y >= WC_SOLAR_FIRST_YEAR && y <= WC_SOLAR_LAST_YEAR) {
        qingming = WC_SOLAR_TERMS[y - WC_SOLAR_FIRST_YEAR].qingming_april_day;
        dongzhi = WC_SOLAR_TERMS[y - WC_SOLAR_FIRST_YEAR].dongzhi_december_day;
    }

    // Statutory holidays first.
    if (lm && lmon == 1 && lday == 1) add(out, "春节", "Spring Festival", true);
    if (new_year_eve) add(out, "除夕", "Chinese New Year's Eve", true);
    if (lm && lmon == 5 && lday == 5) add(out, "端午节", "Dragon Boat Festival", true);
    if (lm && lmon == 8 && lday == 15) add(out, "中秋节", "Mid-Autumn Festival", true);
    if (is_date(m, d, 1, 1)) add(out, "元旦", "New Year's Day", true);
    if (m == 4 && d == qingming) add(out, "清明节", "Qingming Festival", true);
    if (is_date(m, d, 5, 1)) add(out, "劳动节", "Labour Day", true);
    if (is_date(m, d, 10, 1)) add(out, "国庆节", "National Day", true);

    // Traditional festivals.
    if (lm && lmon == 1 && lday == 15) add(out, "元宵节", "Lantern Festival", false);
    if (lm && lmon == 2 && lday == 2) add(out, "龙抬头", "Dragon Head Raising Day", false);
    if (lm && lmon == 7 && lday == 7) add(out, "七夕节", "Qixi Festival", false);
    if (lm && lmon == 7 && lday == 15) add(out, "中元节", "Ghost Festival", false);
    if (lm && lmon == 9 && lday == 9) add(out, "重阳节", "Double Ninth Festival", false);
    if (lm && lmon == 12 && lday == 8) add(out, "腊八节", "Laba Festival", false);
    if (lm && lmon == 12 && lday == 23) add(out, "小年", "Little New Year", false);
    if (m == 12 && d == dongzhi) add(out, "冬至", "Winter Solstice", false);

    // Observances.
    if (is_date(m, d, 2, 14)) add(out, "情人节", "Valentine's Day", false);
    if (is_date(m, d, 3, 8)) add(out, "妇女节", "Women's Day", false);
    if (is_date(m, d, 3, 12)) add(out, "植树节", "Arbor Day", false);
    if (is_date(m, d, 5, 4)) add(out, "青年节", "Youth Day", false);
    if (m == 5 && d == wc_nth_weekday(y, 5, 0, 2)) add(out, "母亲节", "Mother's Day", false);
    if (is_date(m, d, 6, 1)) add(out, "儿童节", "Children's Day", false);
    if (m == 6 && d == wc_nth_weekday(y, 6, 0, 3)) add(out, "父亲节", "Father's Day", false);
    if (is_date(m, d, 7, 1)) add(out, "建党节", "CPC Founding Day", false);
    if (is_date(m, d, 8, 1)) add(out, "建军节", "Army Day", false);
    if (is_date(m, d, 9, 10)) add(out, "教师节", "Teachers' Day", false);
}

static void ireland(int y, int m, int d, wc_holidays_t *out)
{
    int em, ed;
    wc_easter(y, &em, &ed);
    const int64_t today = wc_days_from_civil(y, m, d);
    const int64_t easter = wc_days_from_civil(y, em, ed);

    // St Brigid's Day public holiday (from 2023): 1 Feb if it is a Friday,
    // otherwise the first Monday of February.
    int brigid_public = 0;
    if (y >= 2023) {
        brigid_public = wc_weekday(y, 2, 1) == 5 ? 1 : wc_nth_weekday(y, 2, 1, 1);
    }

    // Public holidays first.
    if (is_date(m, d, 1, 1)) add(out, "新年", "New Year's Day", true);
    if (m == 2 && d == 1 && brigid_public == 1) add(out, "圣布里吉德节", "St Brigid's Day", true);
    if (m == 2 && d == brigid_public && brigid_public != 1) add(out, "圣布里吉德节假期", "St Brigid's Bank Holiday", true);
    if (is_date(m, d, 3, 17)) add(out, "圣帕特里克节", "St Patrick's Day", true);
    if (today == easter + 1) add(out, "复活节星期一", "Easter Monday", true);
    if (m == 5 && d == wc_nth_weekday(y, 5, 1, 1)) add(out, "五月公众假期", "May Bank Holiday", true);
    if (m == 6 && d == wc_nth_weekday(y, 6, 1, 1)) add(out, "六月公众假期", "June Bank Holiday", true);
    if (m == 8 && d == wc_nth_weekday(y, 8, 1, 1)) add(out, "八月公众假期", "August Bank Holiday", true);
    if (m == 10 && d == wc_nth_weekday(y, 10, 1, -1)) add(out, "十月公众假期", "October Bank Holiday", true);
    if (is_date(m, d, 12, 25)) add(out, "圣诞节", "Christmas Day", true);
    if (is_date(m, d, 12, 26)) add(out, "圣斯蒂芬节", "St Stephen's Day", true);

    // Observances.
    if (m == 2 && d == 1 && brigid_public != 1) add(out, "圣布里吉德节", "St Brigid's Day", false);
    if (is_date(m, d, 2, 14)) add(out, "情人节", "Valentine's Day", false);
    if (today == easter - 21) add(out, "母亲节", "Mother's Day", false);
    if (today == easter - 2) add(out, "耶稣受难日", "Good Friday", false);
    if (today == easter) add(out, "复活节", "Easter Sunday", false);
    if (m == 6 && d == wc_nth_weekday(y, 6, 0, 3)) add(out, "父亲节", "Father's Day", false);
    if (is_date(m, d, 10, 31)) add(out, "万圣节前夜", "Halloween", false);
    if (is_date(m, d, 12, 24)) add(out, "平安夜", "Christmas Eve", false);
    if (is_date(m, d, 12, 31)) add(out, "新年前夜", "New Year's Eve", false);
}

bool wc_next_holiday(int region, int y, int m, int d, int max_days, int lang, int *days_ahead,
                     const char **name)
{
    if (region != WC_REGION_CN && region != WC_REGION_IE) return false;
    if (m < 1 || m > 12 || d < 1 || d > wc_days_in_month(y, m)) return false;
    const int64_t today = wc_days_from_civil(y, m, d);
    for (int i = 1; i <= max_days; i++) {
        int ny, nm, nd;
        wc_civil_from_days(today + i, &ny, &nm, &nd);
        wc_holidays_t h;
        wc_holidays_on(region, ny, nm, nd, &h);
        if (h.count > 0) {
            if (days_ahead) *days_ahead = i;
            if (name) *name = lang == WC_LANG_EN ? h.names_en[0] : h.names[0];
            return true;
        }
    }
    return false;
}

void wc_holidays_on(int region, int y, int m, int d, wc_holidays_t *out)
{
    memset(out, 0, sizeof(*out));
    if (m < 1 || m > 12 || d < 1 || d > wc_days_in_month(y, m)) return;
    if (region == WC_REGION_CN) {
        china(y, m, d, out);
    } else if (region == WC_REGION_IE) {
        ireland(y, m, d, out);
    }
}
