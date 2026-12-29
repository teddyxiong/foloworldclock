// main/wc_ui.c -- see wc_ui.h.
#include "wc_ui.h"

#include "wc_holiday.h"
#include "wc_i18n.h"
#include "wc_net.h"
#include "wc_portal_util.h"
#include "wc_time.h"
#include "wc_wifi_list.h"

#include "bsp_battery.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

LV_FONT_DECLARE(wc_font_cjk16);
LV_FONT_DECLARE(wc_font_seg56);

// Anything earlier means the clock has not been set since power-on.
#define WC_MIN_VALID_TIME 1735689600LL  // 2025-01-01T00:00:00Z

#define SCREEN_W 240
#define CARD_X 8
#define CARD_W (SCREEN_W - 2 * CARD_X)
#define PAD 12
#define TICK_MS 500
#define BATTERY_TICKS 60   // read the fuel gauge every 30 s
#define TOAST_TICKS 4

#define COLOR_BG        0x000000
#define COLOR_CARD      0x0D1117
#define COLOR_CARD_LINE 0x1F262F
#define COLOR_TEXT      0xE8EAED
#define COLOR_DIM       0x7D8794
#define COLOR_GOOD      0x3DDC84
#define COLOR_WARN      0xFFB238
#define COLOR_BAD       0xFF6B6B
#define COLOR_SELECT    0x1D3557
#define COLOR_LUNAR     0x9AA4B2

typedef struct {
    uint32_t digit;
    uint32_t ghost;
} accent_t;

// Seven-segment colors per card, with an unlit-segment "ghost" shade.
static const accent_t ACCENTS[WC_CLOCK_ZONES] = {
    { 0x3DFF8A, 0x0F2A1A },
    { 0xFFB238, 0x2E2410 },
};

typedef enum { PAGE_CLOCK, PAGE_SETTINGS, PAGE_PROV, PAGE_HELP, PAGE_WIFI } page_t;

typedef struct {
    lv_obj_t *name;
    lv_obj_t *offset; // right after the name; amber while DST is active
    lv_obj_t *date;   // "12/29 周二", right-aligned on the name row
    lv_obj_t *time;
    lv_obj_t *extra;  // holiday, lunar date or the waiting hint
} card_t;

static wc_config_t s_cfg;
static page_t s_page;
static lv_obj_t *s_scr;
static lv_timer_t *s_timer;

// Clock page.
static card_t s_cards[WC_CLOCK_ZONES];
static lv_obj_t *s_status;
static lv_obj_t *s_battery;
static int64_t s_last_minute;
static uint32_t s_ticks;
static uint32_t s_toast_until;
static char s_toast[24];

// Settings page.
static wc_settings_t s_settings;
static lv_obj_t *s_rows[WC_ITEM_TOTAL];
static lv_obj_t *s_row_names[WC_ITEM_TOTAL];
static lv_obj_t *s_row_values[WC_ITEM_TOTAL];
static lv_obj_t *s_hint;
static char s_notice[32];

// Provisioning page.
static lv_obj_t *s_prov_status;
static wc_prov_state_t s_prov_shown;
static bool s_prov_first_run;  // opened automatically at boot; exit returns to the clock
static bool s_prov_synced_shown;

static lv_obj_t *make_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

static lv_obj_t *make_box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, w, h);
    lv_obj_set_style_bg_color(box, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    return box;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color,
                            const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(label, text);
    return label;
}

static void set_text_if_changed(lv_obj_t *label, const char *text)
{
    if (!label) return;
    const char *cur = lv_label_get_text(label);
    if (!cur || strcmp(cur, text) != 0) lv_label_set_text(label, text);
}

static void set_color(lv_obj_t *obj, uint32_t color)
{
    lv_obj_set_style_text_color(obj, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
}

static void switch_page(page_t page, lv_obj_t *(*build)(void))
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    lv_obj_t *old = s_scr;
    s_page = page;
    s_scr = build();
    lv_screen_load(s_scr);
    if (old) lv_obj_delete(old);
}

// ---------------------------------------------------------------------------
// Clock page
// ---------------------------------------------------------------------------

static void status_text(char *buf, size_t len, uint32_t *color)
{
    const bool synced = wc_net_time_synced();
    switch (wc_net_state()) {
    case WC_NET_NO_CONFIG:
        snprintf(buf, len, "%s", wc_tr(S_STATUS_NO_WIFI));
        *color = COLOR_BAD;
        break;
    case WC_NET_CONNECTING:
        snprintf(buf, len, "%s", wc_tr(S_STATUS_CONNECTING));
        *color = COLOR_WARN;
        break;
    case WC_NET_CONNECTED:
        if (wc_net_slot() == WC_NET_SLOT_PRESET) {
            snprintf(buf, len, "%s", wc_tr(synced ? S_STATUS_HOTSPOT_SYNCED : S_STATUS_HOTSPOT_SYNCING));
        } else {
            snprintf(buf, len, "%s", wc_tr(synced ? S_STATUS_SYNCED : S_STATUS_SYNCING));
        }
        *color = synced ? COLOR_GOOD : COLOR_WARN;
        break;
    case WC_NET_DISCONNECTED:
        snprintf(buf, len, "%s", wc_tr(synced ? S_STATUS_WIFI_LOST : S_STATUS_RECONNECTING));
        *color = COLOR_WARN;
        break;
    default:
        snprintf(buf, len, "%s", wc_tr(S_STATUS_OFFLINE));
        *color = COLOR_BAD;
        break;
    }
}

static void update_status(void)
{
    char text[48];
    uint32_t color = COLOR_DIM;
    if (s_ticks < s_toast_until) {
        snprintf(text, sizeof(text), "%s", s_toast);
        color = COLOR_TEXT;
    } else {
        status_text(text, sizeof(text), &color);
    }
    set_text_if_changed(s_status, text);
    set_color(s_status, color);
}

static void update_battery(void)
{
    const int soc = bsp_battery_soc();
    if (soc < 0) {
        set_text_if_changed(s_battery, "");
        return;
    }
    char text[16];
    snprintf(text, sizeof(text), "%d%%", soc);
    set_text_if_changed(s_battery, text);
    set_color(s_battery, soc <= 15 ? COLOR_BAD : COLOR_DIM);
}

static void update_card(int index, int64_t now, bool valid)
{
    card_t *card = &s_cards[index];
    const int zone = s_cfg.zones[index];
    const wc_zone_t *info = wc_zone_get(zone);
    const int lang = wc_i18n_lang();
    char buf[128];

    if (!valid) {
        wc_format_offset_short(info->std_offset_min, buf, sizeof(buf));
        set_text_if_changed(card->offset, buf);
        set_color(card->offset, COLOR_DIM);
        set_text_if_changed(card->time, "--:--");
        set_text_if_changed(card->date, "");
        set_text_if_changed(card->extra, wc_tr(S_WAITING_SYNC));
        set_color(card->extra, COLOR_DIM);
        return;
    }

    wc_civil_t c;
    int offset = 0;
    bool dst = false;
    wc_zone_local(zone, now, &c, &offset, &dst);

    wc_format_offset_short(offset, buf, sizeof(buf));
    set_text_if_changed(card->offset, buf);
    set_color(card->offset, dst ? COLOR_WARN : COLOR_DIM);

    snprintf(buf, sizeof(buf), "%02d:%02d", c.hour, c.minute);
    set_text_if_changed(card->time, buf);
    snprintf(buf, sizeof(buf), "%d/%d %s", c.month, c.day, wc_weekday_name_lang(c.weekday, lang));
    set_text_if_changed(card->date, buf);

    // Holiday row: [lunar date · ] today's holiday, or the next one's countdown.
    char lunar_text[32] = "";
    wc_lunar_date_t lunar;
    if (info->region == WC_REGION_CN && wc_lunar_from_solar(c.year, c.month, c.day, &lunar)) {
        wc_lunar_format_lang(&lunar, lang, lunar_text, sizeof(lunar_text));
    }
    char event[72] = "";
    uint32_t color = COLOR_LUNAR;
    wc_holidays_t h;
    wc_holidays_on(info->region, c.year, c.month, c.day, &h);
    int days = 0;
    const char *next = NULL;
    if (h.count > 0) {
        const char *const *names = lang == WC_LANG_EN ? h.names_en : h.names;
        snprintf(event, sizeof(event), "%s%s%s", names[0],
                 h.count > 1 ? (lang == WC_LANG_EN ? ", " : " ") : "", h.count > 1 ? names[1] : "");
        color = h.is_public ? COLOR_BAD : COLOR_WARN;
    } else if (wc_next_holiday(info->region, c.year, c.month, c.day, 366, lang, &days, &next)) {
        if (days == 1) {
            snprintf(event, sizeof(event), wc_tr(S_HOLIDAY_TOMORROW), next);
        } else {
            snprintf(event, sizeof(event), wc_tr(S_HOLIDAY_IN_DAYS), next, days);
        }
    }
    snprintf(buf, sizeof(buf), "%s%s%s", lunar_text, lunar_text[0] && event[0] ? " · " : "",
             event);
    set_text_if_changed(card->extra, buf);
    set_color(card->extra, color);
}

static void clock_tick(lv_timer_t *timer)
{
    (void)timer;
    s_ticks++;
    update_status();
    if (s_ticks % BATTERY_TICKS == 0) update_battery();

    const int64_t now = (int64_t)time(NULL);
    const bool valid = now >= WC_MIN_VALID_TIME;
    const int64_t minute = valid ? now / 60 : -1;
    if (minute == s_last_minute) return;
    s_last_minute = minute;
    for (int i = 0; i < WC_CLOCK_ZONES; i++) update_card(i, now, valid);
}

static void build_card(lv_obj_t *scr, int index)
{
    const wc_card_rect_t r = wc_card_rect(index);
    const lv_font_t *seg = &wc_font_seg56;
    card_t *card = &s_cards[index];
    memset(card, 0, sizeof(*card));

    lv_obj_t *box = make_box(scr, CARD_X, r.y, CARD_W, r.h, COLOR_CARD);
    lv_obj_set_style_radius(box, 12, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(COLOR_CARD_LINE), 0);

    // Card is 132 px: name row 6..26, digits 32..90, holiday row 100..120.
    const int name_y = 6;
    const int time_y = 32;
    const int extra_y = 100;
    // Name row: "爱尔兰 +0" on the left, "12/29 周二" on the right.
    card->name = make_label(box, &wc_font_cjk16, COLOR_TEXT,
                            wc_zone_name(s_cfg.zones[index], wc_i18n_lang()));
    lv_obj_set_pos(card->name, PAD, name_y);
    lv_obj_update_layout(card->name);
    card->offset = make_label(box, &wc_font_cjk16, COLOR_DIM, "");
    lv_obj_set_pos(card->offset, PAD + lv_obj_get_width(card->name) + 6, name_y);
    card->date = make_label(box, &wc_font_cjk16, COLOR_TEXT, "");
    lv_obj_align(card->date, LV_ALIGN_TOP_RIGHT, -PAD, name_y);

    // Unlit segments behind the digits give the LCD look; DSEG digits are monospaced.
    lv_obj_t *ghost = make_label(box, seg, ACCENTS[index].ghost, "88:88");
    lv_obj_set_pos(ghost, PAD, time_y);
    card->time = make_label(box, seg, ACCENTS[index].digit, "--:--");
    lv_obj_set_pos(card->time, PAD, time_y);

    card->extra = make_label(box, &wc_font_cjk16, COLOR_LUNAR, "");
    lv_label_set_long_mode(card->extra, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    lv_obj_set_width(card->extra, CARD_W - 2 * PAD);
    lv_obj_set_pos(card->extra, PAD, extra_y);
}

static lv_obj_t *build_clock(void)
{
    lv_obj_t *scr = make_screen();
    memset(s_cards, 0, sizeof(s_cards));
    s_status = make_label(scr, &wc_font_cjk16, COLOR_DIM, "");
    lv_obj_set_pos(s_status, 28, 3);
    s_battery = make_label(scr, &wc_font_cjk16, COLOR_DIM, "");
    lv_obj_align(s_battery, LV_ALIGN_TOP_RIGHT, -28, 3);
    for (int i = 0; i < WC_CLOCK_ZONES; i++) build_card(scr, i);
    lv_obj_t *hint = make_label(scr, &wc_font_cjk16, COLOR_DIM, wc_tr(S_CLOCK_HINT));
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, wc_hint_y() + 1);

    s_last_minute = -2;  // force the first refresh
    s_ticks = 0;
    s_toast_until = 0;
    update_battery();
    clock_tick(NULL);
    s_timer = lv_timer_create(clock_tick, TICK_MS, NULL);
    return scr;
}

static void show_toast(const char *text)
{
    snprintf(s_toast, sizeof(s_toast), "%s", text);
    s_toast_until = s_ticks + TOAST_TICKS;
    update_status();
}

// ---------------------------------------------------------------------------
// Settings page
// ---------------------------------------------------------------------------

static const wc_str_t ITEM_NAMES[WC_ITEM_TOTAL] = {
    [WC_ITEM_ZONE1] = S_ITEM_ZONE1,
    [WC_ITEM_ZONE2] = S_ITEM_ZONE2,
    [WC_ITEM_CHIME] = S_ITEM_CHIME,
    [WC_ITEM_LANGUAGE] = S_ITEM_LANGUAGE,
    [WC_ITEM_PROVISION] = S_ITEM_PROVISION,
    [WC_ITEM_WIFI] = S_ITEM_WIFI,
    [WC_ITEM_BACK] = S_ITEM_BACK,
};

static void render_settings(void)
{
    char buf[40];
    for (int i = 0; i < WC_ITEM_TOTAL; i++) {
        const bool selected = i == s_settings.selected;
        lv_obj_set_style_bg_opa(s_rows[i], selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        set_color(s_row_names[i], COLOR_TEXT);
        uint32_t value_color = COLOR_LUNAR;
        buf[0] = '\0';
        switch (i) {
        case WC_ITEM_ZONE1:
        case WC_ITEM_ZONE2: {
            const char *name = wc_zone_name(s_settings.cfg.zones[i - WC_ITEM_ZONE1], wc_i18n_lang());
            if (selected && s_settings.editing) {
                snprintf(buf, sizeof(buf), "< %s >", name);
                value_color = COLOR_GOOD;
            } else {
                snprintf(buf, sizeof(buf), "%s", name);
            }
            break;
        }
        case WC_ITEM_CHIME:
            snprintf(buf, sizeof(buf), "%s", wc_tr(s_settings.cfg.chime ? S_CHIME_ON : S_CHIME_OFF));
            if (s_settings.cfg.chime) value_color = COLOR_GOOD;
            break;
        case WC_ITEM_LANGUAGE:
            // Each language is named in itself so it can be found from either.
            snprintf(buf, sizeof(buf), "%s", wc_tr_lang(S_LANG_NAME, s_settings.cfg.language));
            break;
        case WC_ITEM_PROVISION: {
            const int saved = wc_net_saved_count();
            if (saved > 0) {
                snprintf(buf, sizeof(buf), wc_tr(S_SAVED_COUNT), saved);
            } else {
                snprintf(buf, sizeof(buf), "%s",
                         wc_tr(wc_net_has_preset() ? S_HOTSPOT_ONLY : S_NOT_SET));
            }
            break;
        }
        case WC_ITEM_WIFI:
            snprintf(buf, sizeof(buf), ">");
            break;
        default:
            break;
        }
        set_text_if_changed(s_row_values[i], buf);
        set_color(s_row_values[i], value_color);
    }
    if (s_notice[0]) {
        set_text_if_changed(s_hint, s_notice);
        set_color(s_hint, COLOR_GOOD);
    } else if (s_settings.editing) {
        set_text_if_changed(s_hint, wc_tr(S_HINT_EDIT_ZONE));
        set_color(s_hint, COLOR_DIM);
    } else {
        set_text_if_changed(s_hint, wc_tr(S_HINT_SETTINGS));
        set_color(s_hint, COLOR_DIM);
    }
}

static void settings_tick(lv_timer_t *timer)
{
    (void)timer;
    render_settings();  // Wi-Fi state can change in the background
}

static lv_obj_t *build_settings(void)
{
    lv_obj_t *scr = make_screen();
    lv_obj_t *title = make_label(scr, &wc_font_cjk16, COLOR_TEXT, wc_tr(S_TITLE_SETTINGS));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);
    for (int i = 0; i < WC_ITEM_TOTAL; i++) {
        s_rows[i] = make_box(scr, 12, 38 + i * 30, SCREEN_W - 24, 27, COLOR_SELECT);
        lv_obj_set_style_radius(s_rows[i], 6, 0);
        s_row_names[i] = make_label(s_rows[i], &wc_font_cjk16, COLOR_TEXT, wc_tr(ITEM_NAMES[i]));
        lv_obj_align(s_row_names[i], LV_ALIGN_LEFT_MID, 10, 0);
        s_row_values[i] = make_label(s_rows[i], &wc_font_cjk16, COLOR_LUNAR, "");
        lv_obj_align(s_row_values[i], LV_ALIGN_RIGHT_MID, -10, 0);
    }
    s_hint = make_label(scr, &wc_font_cjk16, COLOR_DIM, "");
    lv_obj_set_width(s_hint, SCREEN_W - 40);
    lv_obj_set_style_text_align(s_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_hint, LV_ALIGN_TOP_MID, 0, 252);
    render_settings();
    s_timer = lv_timer_create(settings_tick, TICK_MS, NULL);
    return scr;
}

static void render_wifi(void);

void wc_ui_settings_notice(const char *text)
{
    snprintf(s_notice, sizeof(s_notice), "%s", text ? text : "");
    if (s_page == PAGE_SETTINGS) render_settings();
    if (s_page == PAGE_WIFI) render_wifi();
}

// ---------------------------------------------------------------------------
// Wi-Fi page: saved networks, delete one or all
// ---------------------------------------------------------------------------

#define WIFI_ROWS (WC_WIFI_MAX + 2)
#define WIFI_ROW_TEXT_W (SCREEN_W - 24 - 20)  // row width minus left/right padding

static wc_wifi_page_t s_wifi_page;
static int s_wifi_count;
static int s_pending_index = -1;
static lv_obj_t *s_wifi_rows[WIFI_ROWS];
static lv_obj_t *s_wifi_names[WIFI_ROWS];
static lv_obj_t *s_wifi_values[WIFI_ROWS];
static lv_obj_t *s_wifi_info;
static lv_obj_t *s_wifi_hint;

static void render_wifi(void)
{
    char ssids[WC_WIFI_MAX][WC_SSID_MAX + 1];
    int connected = -1;
    const int n = wc_net_saved_ssids(ssids, WC_WIFI_MAX, &connected);
    s_wifi_count = n;
    const int rows = wc_wifi_page_rows(n);
    if (s_wifi_page.selected >= rows) s_wifi_page.selected = rows - 1;

    for (int r = 0; r < WIFI_ROWS; r++) {
        if (r >= rows) {
            lv_obj_add_flag(s_wifi_rows[r], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_wifi_rows[r], LV_OBJ_FLAG_HIDDEN);
        const bool selected = r == s_wifi_page.selected;
        const bool confirm = selected && s_wifi_page.confirm;
        lv_obj_set_style_bg_opa(s_wifi_rows[r], selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        char name[WC_SSID_MAX + 1];
        const char *value = "";
        uint32_t name_color = COLOR_TEXT;
        uint32_t value_color = COLOR_LUNAR;
        if (r < n) {
            wc_ssid_display(ssids[r], WC_SSID_MAX, name, sizeof(name));
            if (confirm) {
                value = wc_tr(S_CONFIRM_DELETE);
                value_color = COLOR_BAD;
            } else if (r == connected) {
                value = wc_tr(S_CONNECTED);
                value_color = COLOR_GOOD;
            }
        } else if (r == n) {
            snprintf(name, sizeof(name), "%s", wc_tr(S_DELETE_ALL));
            if (n == 0) name_color = COLOR_DIM;
            if (confirm) {
                value = wc_tr(S_CONFIRM_CLEAR);
                value_color = COLOR_BAD;
            }
        } else {
            snprintf(name, sizeof(name), "%s", wc_tr(S_BACK));
        }
        set_text_if_changed(s_wifi_values[r], value);
        set_color(s_wifi_values[r], value_color);
        // Long network names end in "..." before the right-hand label.
        lv_obj_update_layout(s_wifi_values[r]);
        const int value_w = value[0] ? lv_obj_get_width(s_wifi_values[r]) + 8 : 0;
        lv_obj_set_width(s_wifi_names[r], WIFI_ROW_TEXT_W - value_w);
        set_text_if_changed(s_wifi_names[r], name);
        set_color(s_wifi_names[r], name_color);
    }
    lv_obj_align(s_wifi_info, LV_ALIGN_TOP_MID, 0, 42 + rows * 32 + 8);
    if (n == 0) {
        set_text_if_changed(s_wifi_info, wc_tr(S_WIFI_EMPTY));
    } else if (wc_net_has_preset()) {
        set_text_if_changed(s_wifi_info, wc_tr(S_WIFI_PRESET));
    } else {
        set_text_if_changed(s_wifi_info, wc_tr(S_WIFI_INFO));
    }
    if (s_notice[0]) {
        set_text_if_changed(s_wifi_hint, s_notice);
        set_color(s_wifi_hint, COLOR_GOOD);
    } else {
        set_text_if_changed(s_wifi_hint, wc_tr(S_HINT_WIFI));
        set_color(s_wifi_hint, COLOR_DIM);
    }
}

static void wifi_tick(lv_timer_t *timer)
{
    (void)timer;
    render_wifi();  // connection state and the list change in the background
}

static lv_obj_t *build_wifi(void)
{
    lv_obj_t *scr = make_screen();
    lv_obj_t *title = make_label(scr, &wc_font_cjk16, COLOR_TEXT, wc_tr(S_TITLE_WIFI));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);
    for (int r = 0; r < WIFI_ROWS; r++) {
        s_wifi_rows[r] = make_box(scr, 12, 42 + r * 32, SCREEN_W - 24, 28, COLOR_SELECT);
        lv_obj_set_style_radius(s_wifi_rows[r], 6, 0);
        s_wifi_names[r] = make_label(s_wifi_rows[r], &wc_font_cjk16, COLOR_TEXT, "");
        lv_label_set_long_mode(s_wifi_names[r], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(s_wifi_names[r], WIFI_ROW_TEXT_W);
        lv_obj_align(s_wifi_names[r], LV_ALIGN_LEFT_MID, 10, 0);
        s_wifi_values[r] = make_label(s_wifi_rows[r], &wc_font_cjk16, COLOR_LUNAR, "");
        lv_obj_align(s_wifi_values[r], LV_ALIGN_RIGHT_MID, -10, 0);
    }
    s_wifi_info = make_label(scr, &wc_font_cjk16, COLOR_DIM, "");
    lv_obj_set_width(s_wifi_info, SCREEN_W - 32);
    lv_obj_set_style_text_align(s_wifi_info, LV_TEXT_ALIGN_CENTER, 0);
    s_wifi_hint = make_label(scr, &wc_font_cjk16, COLOR_DIM, "");
    lv_obj_set_width(s_wifi_hint, SCREEN_W - 40);
    lv_obj_set_style_text_align(s_wifi_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_wifi_hint, LV_ALIGN_TOP_MID, 0, 262);
    render_wifi();
    s_timer = lv_timer_create(wifi_tick, TICK_MS, NULL);
    return scr;
}

static wc_ui_action_t wifi_key(wc_key_t key)
{
    s_notice[0] = '\0';
    int index = -1;
    switch (wc_wifi_page_key(&s_wifi_page, s_wifi_count, key, &index)) {
    case WC_WP_REDRAW:
        render_wifi();
        return WC_UI_NONE;
    case WC_WP_FORGET:
        s_pending_index = index;
        render_wifi();
        return WC_UI_WIFI_FORGET;
    case WC_WP_FORGET_ALL:
        render_wifi();
        return WC_UI_CLEAR_WIFI;
    case WC_WP_BACK:
        switch_page(PAGE_SETTINGS, build_settings);
        return WC_UI_NONE;
    default:
        return WC_UI_NONE;
    }
}

int wc_ui_pending_index(void)
{
    return s_pending_index;
}

// ---------------------------------------------------------------------------
// Provisioning page
// ---------------------------------------------------------------------------

#define PROV_QR_SIZE 132
#define PROV_QR_BORDER 6

static lv_obj_t *s_prov_qr;
static lv_obj_t *s_prov_info;
static bool s_prov_qr_ready;
static int s_prov_success_ticks;
static wc_ui_notify_t s_auto_return_notify;

// After a successful setup, wait this long (the setup page polls once a second
// and shows the result) and then leave the page on the user's behalf.
#define PROV_AUTO_RETURN_TICKS 10  // x 300 ms

void wc_ui_set_auto_return_notify(wc_ui_notify_t notify)
{
    s_auto_return_notify = notify;
}

// The hotspot starts after the page is built: fill the QR code once it is up.
static void prov_show_hotspot(void)
{
    char ssid[24], password[12], ip[16], qr[96], info[128];
    wc_prov_ap_info(ssid, sizeof(ssid), password, sizeof(password), ip, sizeof(ip));
    if (ssid[0] == '\0' || !wc_wifi_qr_text(ssid, password, qr, sizeof(qr))) return;
    if (lv_qrcode_update(s_prov_qr, qr, (uint32_t)strlen(qr)) != LV_RESULT_OK) return;
    lv_obj_remove_flag(s_prov_qr, LV_OBJ_FLAG_HIDDEN);
    snprintf(info, sizeof(info), wc_tr(S_PROV_INFO), ssid, password, ip);
    lv_label_set_text(s_prov_info, info);
    set_color(s_prov_info, COLOR_TEXT);
    s_prov_qr_ready = true;
}

static void prov_tick(lv_timer_t *timer)
{
    (void)timer;
    const wc_prov_state_t state = wc_prov_state();
    const bool synced = wc_net_time_synced();
    if (!s_prov_qr_ready && state >= WC_PROV_WAITING && state != WC_PROV_FAILED) {
        prov_show_hotspot();
    }
    if (state == WC_PROV_SUCCESS) {
        // Ask the input task (once) to leave the page and stop the hotspot.
        if (++s_prov_success_ticks == PROV_AUTO_RETURN_TICKS && s_auto_return_notify) {
            s_auto_return_notify();
        }
    } else {
        s_prov_success_ticks = 0;
    }
    if (state == s_prov_shown && synced == s_prov_synced_shown) return;
    s_prov_shown = state;
    s_prov_synced_shown = synced;
    const char *text = "";
    uint32_t color = COLOR_WARN;
    switch (state) {
    case WC_PROV_STARTING:
        text = wc_tr(S_PROV_STARTING);
        break;
    case WC_PROV_WAITING:
        text = wc_tr(S_PROV_WAITING);
        break;
    case WC_PROV_PHONE:
        text = wc_tr(S_PROV_PHONE);
        break;
    case WC_PROV_CONNECTING:
        text = wc_tr(S_PROV_CONNECTING);
        break;
    case WC_PROV_SUCCESS:
        text = wc_tr(S_PROV_SUCCESS);
        color = COLOR_GOOD;
        break;
    case WC_PROV_WIFI_FAILED:
        text = wc_tr(S_PROV_WIFI_FAILED);
        color = COLOR_BAD;
        break;
    case WC_PROV_FAILED:
        text = wc_tr(S_PROV_FAILED);
        color = COLOR_BAD;
        break;
    default:
        break;
    }
    lv_label_set_text(s_prov_status, text);
    set_color(s_prov_status, color);
}

static lv_obj_t *build_prov(void)
{
    lv_obj_t *scr = make_screen();
    lv_obj_t *title = make_label(scr, &wc_font_cjk16, COLOR_TEXT,
                                 wc_tr(s_prov_first_run ? S_PROV_TITLE_FIRST : S_PROV_TITLE));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);

    // Scanning the Wi-Fi QR code joins the hotspot; the setup page then opens.
    s_prov_qr = lv_qrcode_create(scr);
    lv_qrcode_set_size(s_prov_qr, PROV_QR_SIZE);
    lv_qrcode_set_dark_color(s_prov_qr, lv_color_hex(0x000000));
    lv_qrcode_set_light_color(s_prov_qr, lv_color_hex(0xFFFFFF));
    lv_obj_set_style_border_color(s_prov_qr, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(s_prov_qr, PROV_QR_BORDER, 0);
    lv_obj_align(s_prov_qr, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_add_flag(s_prov_qr, LV_OBJ_FLAG_HIDDEN);
    s_prov_qr_ready = false;
    s_prov_success_ticks = 0;

    s_prov_info = make_label(scr, &wc_font_cjk16, COLOR_DIM, wc_tr(S_PROV_STARTING));
    lv_obj_set_width(s_prov_info, SCREEN_W - 32);
    lv_obj_set_style_text_align(s_prov_info, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_prov_info, LV_ALIGN_TOP_MID, 0, 34 + PROV_QR_SIZE + 2 * PROV_QR_BORDER + 4);

    s_prov_status = make_label(scr, &wc_font_cjk16, COLOR_WARN, "");
    lv_obj_set_width(s_prov_status, SCREEN_W - 24);
    lv_obj_set_style_text_align(s_prov_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_prov_status, LV_ALIGN_TOP_MID, 0, 254);
    lv_obj_t *hint = make_label(scr, &wc_font_cjk16, COLOR_DIM,
                                wc_tr(s_prov_first_run ? S_HINT_SKIP : S_HINT_BACK));
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 290);
    s_prov_shown = (wc_prov_state_t)-1;
    s_prov_synced_shown = false;
    prov_tick(NULL);
    s_timer = lv_timer_create(prov_tick, 300, NULL);
    return scr;
}

// ---------------------------------------------------------------------------
// Help page
// ---------------------------------------------------------------------------

#define HELP_SCROLL_PX 80

static lv_obj_t *s_help_box;

static lv_obj_t *build_help(void)
{
    lv_obj_t *scr = make_screen();
    lv_obj_t *title = make_label(scr, &wc_font_cjk16, COLOR_TEXT, wc_tr(S_HELP_TITLE));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);

    s_help_box = lv_obj_create(scr);
    lv_obj_remove_style_all(s_help_box);
    lv_obj_set_pos(s_help_box, 14, 38);
    lv_obj_set_size(s_help_box, SCREEN_W - 28, 244);
    lv_obj_set_scroll_dir(s_help_box, LV_DIR_VER);
    lv_obj_set_style_bg_color(s_help_box, lv_color_hex(COLOR_DIM), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_help_box, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(s_help_box, 3, LV_PART_SCROLLBAR);

    lv_obj_t *text = make_label(s_help_box, &wc_font_cjk16, COLOR_LUNAR, wc_tr(S_HELP_TEXT));
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(text, SCREEN_W - 36);
    lv_obj_set_style_text_line_space(text, 3, 0);

    lv_obj_t *hint = make_label(scr, &wc_font_cjk16, COLOR_DIM, wc_tr(S_HELP_HINT));
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 292);
    return scr;
}

static wc_ui_action_t help_key(wc_key_t key)
{
    if (key == WC_KEY_UP || key == WC_KEY_DOWN) {
        const int dy = key == WC_KEY_UP ? HELP_SCROLL_PX : -HELP_SCROLL_PX;
        lv_obj_scroll_by_bounded(s_help_box, 0, dy, LV_ANIM_ON);
        return WC_UI_NONE;
    }
    s_help_box = NULL;
    switch_page(PAGE_CLOCK, build_clock);
    return WC_UI_NONE;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void wc_ui_start(const wc_config_t *cfg)
{
    s_cfg = *cfg;
    wc_config_sanitize(&s_cfg);
    wc_i18n_set(s_cfg.language);
    switch_page(PAGE_CLOCK, build_clock);
}

const wc_config_t *wc_ui_config(void)
{
    return &s_cfg;
}

static wc_ui_action_t clock_key(wc_key_t key)
{
    if (key == WC_KEY_OK_LONG) {
        wc_settings_begin(&s_settings, &s_cfg);
        s_notice[0] = '\0';
        switch_page(PAGE_SETTINGS, build_settings);
        return WC_UI_NONE;
    }
    if (key == WC_KEY_OK) {
        switch_page(PAGE_HELP, build_help);
        return WC_UI_NONE;
    }
    if (key != WC_KEY_UP && key != WC_KEY_DOWN) return WC_UI_NONE;
    int level = s_cfg.brightness;
    if (key == WC_KEY_UP && level > 0) level--;
    if (key == WC_KEY_DOWN && level < WC_BRIGHTNESS_LEVELS - 1) level++;
    char text[24];
    snprintf(text, sizeof(text), wc_tr(S_BRIGHTNESS), wc_brightness_percent(level));
    show_toast(text);
    if (level == s_cfg.brightness) return WC_UI_NONE;
    s_cfg.brightness = (uint8_t)level;
    return WC_UI_APPLY_BACKLIGHT;
}

static wc_ui_action_t settings_key(wc_key_t key)
{
    s_notice[0] = '\0';
    switch (wc_settings_key(&s_settings, key)) {
    case WC_SET_REDRAW:
        render_settings();
        return WC_UI_NONE;
    case WC_SET_EXIT:
        s_settings.cfg.brightness = s_cfg.brightness;
        s_cfg = s_settings.cfg;
        switch_page(PAGE_CLOCK, build_clock);
        return WC_UI_SAVE_CONFIG;
    case WC_SET_PROVISION:
        switch_page(PAGE_PROV, build_prov);
        return WC_UI_PROV_START;
    case WC_SET_CHIME_TEST:
        render_settings();
        return WC_UI_CHIME_PREVIEW;
    case WC_SET_LANGUAGE:
        // Switch right away so the page itself shows the choice; saved on exit.
        wc_i18n_set(s_settings.cfg.language);
        switch_page(PAGE_SETTINGS, build_settings);
        return WC_UI_NONE;
    case WC_SET_WIFI_PAGE:
        wc_wifi_page_begin(&s_wifi_page);
        switch_page(PAGE_WIFI, build_wifi);
        return WC_UI_NONE;
    default:
        return WC_UI_NONE;
    }
}

static wc_ui_action_t prov_key(wc_key_t key)
{
    const bool done = wc_prov_state() == WC_PROV_SUCCESS && key == WC_KEY_OK;
    if (key != WC_KEY_OK_LONG && !done) return WC_UI_NONE;
    if (s_prov_first_run) {
        // First-run provisioning was opened from the clock: go straight back.
        s_prov_first_run = false;
        switch_page(PAGE_CLOCK, build_clock);
    } else {
        switch_page(PAGE_SETTINGS, build_settings);
    }
    return WC_UI_PROV_STOP;
}

wc_ui_action_t wc_ui_prov_auto_return(void)
{
    // Ignore a late request: the user may already have left the page.
    if (s_page != PAGE_PROV || wc_prov_state() != WC_PROV_SUCCESS) return WC_UI_NONE;
    return prov_key(WC_KEY_OK);
}

wc_ui_action_t wc_ui_first_run_setup(void)
{
    if (s_page != PAGE_CLOCK) return WC_UI_NONE;  // the user is already elsewhere
    s_prov_first_run = true;
    switch_page(PAGE_PROV, build_prov);
    return WC_UI_PROV_START;
}

wc_ui_action_t wc_ui_key(wc_key_t key)
{
    switch (s_page) {
    case PAGE_CLOCK:
        return clock_key(key);
    case PAGE_SETTINGS:
        return settings_key(key);
    case PAGE_PROV:
        return prov_key(key);
    case PAGE_HELP:
        return help_key(key);
    case PAGE_WIFI:
        return wifi_key(key);
    default:
        return WC_UI_NONE;
    }
}
