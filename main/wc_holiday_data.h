// main/wc_holiday_data.h -- generated calendar tables (see tools/gen_world_clock_data.py).
#pragma once

#include <stdint.h>

#define WC_LUNAR_FIRST_YEAR 1999
#define WC_LUNAR_LAST_YEAR  2100
#define WC_SOLAR_FIRST_YEAR 2000
#define WC_SOLAR_LAST_YEAR  2100

typedef struct {
    uint16_t month_bits;   // bit i set: i-th month (leap month in sequence) has 30 days
    uint8_t leap_month;    // 0 = none, otherwise the leap month follows this month
    uint8_t new_year_doy;  // 0-based day of the Gregorian year of lunar new year
} wc_lunar_year_t;

typedef struct {
    uint8_t qingming_april_day;
    uint8_t dongzhi_december_day;
} wc_solar_terms_t;

extern const wc_lunar_year_t WC_LUNAR_YEARS[WC_LUNAR_LAST_YEAR - WC_LUNAR_FIRST_YEAR + 1];
extern const wc_solar_terms_t WC_SOLAR_TERMS[WC_SOLAR_LAST_YEAR - WC_SOLAR_FIRST_YEAR + 1];
