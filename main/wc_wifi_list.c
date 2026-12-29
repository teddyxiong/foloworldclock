// main/wc_wifi_list.c -- see wc_wifi_list.h.
#include "wc_wifi_list.h"

#include <stdio.h>
#include <string.h>

void wc_wifi_list_init(wc_wifi_list_t *list)
{
    memset(list, 0, sizeof(*list));
    list->version = WC_WIFI_LIST_VERSION;
}

bool wc_wifi_list_sanitize(wc_wifi_list_t *list)
{
    if (list->version != WC_WIFI_LIST_VERSION) return false;
    if (list->count > WC_WIFI_MAX) list->count = WC_WIFI_MAX;
    int kept = 0;
    for (int i = 0; i < list->count; i++) {
        wc_wifi_entry_t *e = &list->items[i];
        e->ssid[WC_SSID_MAX] = '\0';
        e->password[WC_PASSWORD_MAX] = '\0';
        if (e->ssid[0] == '\0') continue;
        if (kept != i) list->items[kept] = *e;
        kept++;
    }
    for (int i = kept; i < WC_WIFI_MAX; i++) memset(&list->items[i], 0, sizeof(list->items[i]));
    list->count = (uint8_t)kept;
    return true;
}

int wc_wifi_list_find(const wc_wifi_list_t *list, const char *ssid)
{
    if (!ssid) return -1;
    for (int i = 0; i < list->count; i++) {
        if (strncmp(list->items[i].ssid, ssid, WC_SSID_MAX) == 0) return i;
    }
    return -1;
}

static void copy_field(char *dst, size_t cap, const char *src)
{
    // cap includes the terminator.
    size_t n = src ? strnlen(src, cap - 1) : 0;
    memcpy(dst, src ? src : "", n);
    memset(dst + n, 0, cap - n);
}

bool wc_wifi_list_promote(wc_wifi_list_t *list, const char *ssid, const char *password)
{
    if (!ssid || ssid[0] == '\0') return false;
    wc_wifi_entry_t entry;
    copy_field(entry.ssid, sizeof(entry.ssid), ssid);
    copy_field(entry.password, sizeof(entry.password), password);

    int at = wc_wifi_list_find(list, entry.ssid);
    if (at == 0 && memcmp(&list->items[0], &entry, sizeof(entry)) == 0) return false;
    if (at < 0) {
        at = list->count < WC_WIFI_MAX ? list->count : WC_WIFI_MAX - 1;
        if (list->count < WC_WIFI_MAX) list->count++;
    }
    for (int i = at; i > 0; i--) list->items[i] = list->items[i - 1];
    list->items[0] = entry;
    return true;
}

bool wc_wifi_list_remove(wc_wifi_list_t *list, int index)
{
    if (index < 0 || index >= list->count) return false;
    for (int i = index; i + 1 < list->count; i++) list->items[i] = list->items[i + 1];
    list->count--;
    memset(&list->items[list->count], 0, sizeof(list->items[0]));
    return true;
}

bool wc_wifi_needs_setup(int saved_count, bool has_builtin)
{
    return saved_count <= 0 && !has_builtin;
}

int wc_wifi_pick(const wc_wifi_entry_t *candidates, int count, const char *const *seen,
                 size_t seen_count, uint32_t failed_mask)
{
    for (int i = 0; i < count && i < 32; i++) {
        if (failed_mask & (1u << i)) continue;
        if (candidates[i].ssid[0] == '\0') continue;
        for (size_t k = 0; k < seen_count; k++) {
            if (seen[k] && strncmp(candidates[i].ssid, seen[k], WC_SSID_MAX) == 0) return i;
        }
    }
    return -1;
}

void wc_ssid_display(const char *ssid, size_t max_chars, char *out, size_t len)
{
    if (!out || len == 0) return;
    size_t o = 0;
    const size_t n = ssid ? strnlen(ssid, WC_SSID_MAX) : 0;
    const bool cut = n > max_chars && max_chars >= 2;
    const size_t keep = cut ? max_chars - 2 : n;
    for (size_t i = 0; i < keep && o + 1 < len; i++) {
        const unsigned char c = (unsigned char)ssid[i];
        out[o++] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
    }
    for (int i = 0; cut && i < 2 && o + 1 < len; i++) out[o++] = '.';
    out[o] = '\0';
}

void wc_wifi_page_begin(wc_wifi_page_t *p)
{
    p->selected = 0;
    p->confirm = false;
}

int wc_wifi_page_rows(int count)
{
    return count + 2;
}

wc_wp_action_t wc_wifi_page_key(wc_wifi_page_t *p, int count, wc_key_t key, int *index)
{
    const int rows = wc_wifi_page_rows(count);
    if (p->selected >= rows) p->selected = rows - 1;
    if (key == WC_KEY_OK_LONG) {
        p->confirm = false;
        return WC_WP_BACK;
    }
    if (key == WC_KEY_UP || key == WC_KEY_DOWN) {
        p->confirm = false;
        const int step = key == WC_KEY_UP ? -1 : 1;
        p->selected = (p->selected + step + rows) % rows;
        return WC_WP_REDRAW;
    }
    // OK
    if (p->selected == rows - 1) return WC_WP_BACK;
    const bool clear_all = p->selected == count;
    if (clear_all && count == 0) return WC_WP_NONE;
    if (!p->confirm) {
        p->confirm = true;
        return WC_WP_REDRAW;
    }
    p->confirm = false;
    if (clear_all) return WC_WP_FORGET_ALL;
    if (index) *index = p->selected;
    // After the list shrinks, stay on the last remaining network (or "clear all").
    const int remaining = count - 1;
    if (p->selected >= remaining) p->selected = remaining > 0 ? remaining - 1 : 0;
    return WC_WP_FORGET;
}
