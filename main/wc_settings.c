// main/wc_settings.c -- see wc_settings.h.
#include "wc_settings.h"

#include "wc_time.h"

#include <string.h>

#define CARD_GAP 4

void wc_config_default(wc_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->version = WC_CONFIG_VERSION;
    cfg->count = WC_CLOCK_ZONES;
    cfg->zones[0] = WC_ZONE_IRELAND;
    cfg->zones[1] = WC_ZONE_BEIJING;
    cfg->zones[2] = WC_ZONE_TOKYO;
    cfg->brightness = 0;
    cfg->chime = 1;
    cfg->language = WC_DEFAULT_LANG;
}

bool wc_config_from_blob(const void *blob, size_t len, wc_config_t *out)
{
    const uint8_t *b = blob;
    if (!b || len == 0) return false;
    wc_config_default(out);
    // Each version appends fields; older blobs keep the defaults for the new ones.
    if ((b[0] == 1 && len == 6) || (b[0] == 2 && len == 7)) {
        memcpy(out, b, len);
        out->version = WC_CONFIG_VERSION;
    } else if (b[0] == WC_CONFIG_VERSION && len == sizeof(*out)) {
        memcpy(out, b, len);
    } else {
        return false;
    }
    wc_config_sanitize(out);
    return true;
}

bool wc_config_sanitize(wc_config_t *cfg)
{
    wc_config_t def;
    wc_config_default(&def);
    if (cfg->version != WC_CONFIG_VERSION) {
        *cfg = def;
        return true;
    }
    bool changed = false;
    if (cfg->count != WC_CLOCK_ZONES) {  // older firmware allowed 3
        cfg->count = WC_CLOCK_ZONES;
        changed = true;
    }
    for (int i = 0; i < WC_STORED_ZONES; i++) {
        if (cfg->zones[i] >= WC_ZONE_COUNT) {
            cfg->zones[i] = def.zones[i];
            changed = true;
        }
    }
    if (cfg->brightness >= WC_BRIGHTNESS_LEVELS) {
        cfg->brightness = def.brightness;
        changed = true;
    }
    if (cfg->chime > 1) {
        cfg->chime = def.chime;
        changed = true;
    }
    if (cfg->language >= WC_LANG_COUNT) {
        cfg->language = def.language;
        changed = true;
    }
    return changed;
}

int wc_brightness_percent(int level)
{
    static const int LEVELS[WC_BRIGHTNESS_LEVELS] = { 100, 70, 40, 15 };
    if (level < 0 || level >= WC_BRIGHTNESS_LEVELS) return LEVELS[0];
    return LEVELS[level];
}

void wc_settings_begin(wc_settings_t *s, const wc_config_t *cfg)
{
    memset(s, 0, sizeof(*s));
    s->cfg = *cfg;
    wc_config_sanitize(&s->cfg);
    s->selected = WC_ITEM_ZONE1;
}

wc_set_action_t wc_settings_key(wc_settings_t *s, wc_key_t key)
{
    if (key == WC_KEY_OK_LONG) {
        s->editing = false;
        return WC_SET_EXIT;
    }

    if (s->editing) {
        uint8_t *zone = &s->cfg.zones[s->selected - WC_ITEM_ZONE1];
        if (key == WC_KEY_UP) {
            *zone = (uint8_t)((*zone + WC_ZONE_COUNT - 1) % WC_ZONE_COUNT);
        } else if (key == WC_KEY_DOWN) {
            *zone = (uint8_t)((*zone + 1) % WC_ZONE_COUNT);
        } else {
            s->editing = false;
        }
        return WC_SET_REDRAW;
    }

    if (key == WC_KEY_UP || key == WC_KEY_DOWN) {
        const int step = key == WC_KEY_UP ? -1 : 1;
        s->selected = (s->selected + step + WC_ITEM_TOTAL) % WC_ITEM_TOTAL;
        return WC_SET_REDRAW;
    }

    switch (s->selected) {
    case WC_ITEM_ZONE1:
    case WC_ITEM_ZONE2:
        s->editing = true;
        return WC_SET_REDRAW;
    case WC_ITEM_CHIME:
        s->cfg.chime = s->cfg.chime ? 0 : 1;
        return s->cfg.chime ? WC_SET_CHIME_TEST : WC_SET_REDRAW;
    case WC_ITEM_LANGUAGE:
        s->cfg.language = (uint8_t)((s->cfg.language + 1) % WC_LANG_COUNT);
        return WC_SET_LANGUAGE;
    case WC_ITEM_PROVISION:
        return WC_SET_PROVISION;
    case WC_ITEM_WIFI:
        return WC_SET_WIFI_PAGE;
    case WC_ITEM_BACK:
        return WC_SET_EXIT;
    default:
        return WC_SET_NONE;
    }
}

wc_card_rect_t wc_card_rect(int index)
{
    wc_card_rect_t r = { 0, 0 };
    if (index < 0 || index >= WC_CLOCK_ZONES) return r;
    const int avail = WC_SCREEN_H - WC_STATUS_BAR_H - WC_HINT_H - CARD_GAP * (WC_CLOCK_ZONES - 1);
    r.h = avail / WC_CLOCK_ZONES;
    r.y = WC_STATUS_BAR_H + index * (r.h + CARD_GAP);
    return r;
}

int wc_hint_y(void)
{
    return WC_SCREEN_H - WC_HINT_H;
}
