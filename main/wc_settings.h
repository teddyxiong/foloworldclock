// main/wc_settings.h -- persisted configuration and the settings-page state machine.
// Pure C (no ESP-IDF/LVGL) so it is covered by host tests.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WC_CONFIG_VERSION 3   // 2 added `chime`, 3 added `language`; older blobs migrate
#define WC_CLOCK_ZONES 2      // zones shown on the clock page
#define WC_STORED_ZONES 3     // slots in the stored blob (kept for NVS compatibility)
#define WC_BRIGHTNESS_LEVELS 4

// Default UI language for a fresh device (and for settings saved before
// version 3). The overseas build sets WC_DEFAULT_LANGUAGE_EN (WC_DEFAULT_LANG=en).
#ifdef WC_DEFAULT_LANGUAGE_EN
#define WC_DEFAULT_LANG 1   // WC_LANG_EN
#else
#define WC_DEFAULT_LANG 0   // WC_LANG_ZH
#endif

// Stored in NVS as a blob; keep the layout unchanged.
typedef struct {
    uint8_t version;
    uint8_t count;                    // always WC_CLOCK_ZONES
    uint8_t zones[WC_STORED_ZONES];   // wc_zone_id_t; only the first WC_CLOCK_ZONES are shown
    uint8_t brightness;               // index into wc_brightness_percent()
    uint8_t chime;                    // 1 = hourly chime on (added in version 2)
    uint8_t language;                 // wc_lang_t (added in version 3)
} wc_config_t;

void wc_config_default(wc_config_t *cfg);
// Decodes a stored blob (version 1, 2 or 3) and sanitizes it. False if unusable.
bool wc_config_from_blob(const void *blob, size_t len, wc_config_t *out);
// Repairs out-of-range fields; returns true if anything changed.
bool wc_config_sanitize(wc_config_t *cfg);
int wc_brightness_percent(int level);

typedef enum {
    WC_KEY_UP = 0,
    WC_KEY_DOWN,
    WC_KEY_OK,
    WC_KEY_OK_LONG,
} wc_key_t;

typedef enum {
    WC_ITEM_ZONE1 = 0,
    WC_ITEM_ZONE2,
    WC_ITEM_CHIME,
    WC_ITEM_LANGUAGE,
    WC_ITEM_PROVISION,
    WC_ITEM_WIFI,        // saved networks page
    WC_ITEM_BACK,
    WC_ITEM_TOTAL,
} wc_item_t;

typedef enum {
    WC_SET_NONE = 0,     // nothing changed
    WC_SET_REDRAW,       // state changed, redraw the page
    WC_SET_EXIT,         // leave settings and save cfg
    WC_SET_PROVISION,    // open Bluetooth provisioning
    WC_SET_WIFI_PAGE,    // open the saved-networks page
    WC_SET_CHIME_TEST,   // chime was switched on: redraw and play it once
    WC_SET_LANGUAGE,     // language changed: apply it and rebuild the page
} wc_set_action_t;

typedef struct {
    wc_config_t cfg;
    int selected;        // wc_item_t
    bool editing;        // zone item: UP/DOWN change the zone
} wc_settings_t;

void wc_settings_begin(wc_settings_t *s, const wc_config_t *cfg);
wc_set_action_t wc_settings_key(wc_settings_t *s, wc_key_t key);

// Clock-page geometry on the 240 x 320 screen: status bar, two cards, hint row.
#define WC_SCREEN_H 320
#define WC_STATUS_BAR_H 28
#define WC_HINT_H 24
typedef struct {
    int y;
    int h;
} wc_card_rect_t;

wc_card_rect_t wc_card_rect(int index);
// Top of the bottom hint row.
int wc_hint_y(void);
