// main/wc_wifi_list.h -- saved Wi-Fi networks, network choice and the Wi-Fi page.
// Pure C (no ESP-IDF/LVGL) so it is covered by host tests.
#pragma once

#include "wc_settings.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WC_WIFI_MAX 3
#define WC_WIFI_LIST_VERSION 1
#define WC_SSID_MAX 32
#define WC_PASSWORD_MAX 64

typedef struct {
    char ssid[WC_SSID_MAX + 1];
    char password[WC_PASSWORD_MAX + 1];
} wc_wifi_entry_t;

// Stored in NVS as a blob. Index 0 has the highest priority (last connected).
typedef struct {
    uint8_t version;
    uint8_t count;
    wc_wifi_entry_t items[WC_WIFI_MAX];
} wc_wifi_list_t;

void wc_wifi_list_init(wc_wifi_list_t *list);
// Repairs a loaded blob (terminators, count); false if the version is unknown.
bool wc_wifi_list_sanitize(wc_wifi_list_t *list);
int wc_wifi_list_find(const wc_wifi_list_t *list, const char *ssid);
// Adds or updates a network and moves it to the front; the oldest drops out when full.
// Returns true if the list changed.
bool wc_wifi_list_promote(wc_wifi_list_t *list, const char *ssid, const char *password);
bool wc_wifi_list_remove(wc_wifi_list_t *list, int index);

// First-run setup is needed when nothing could ever connect: no saved network
// and no built-in one.
bool wc_wifi_needs_setup(int saved_count, bool has_builtin);

// Index of the highest-priority candidate whose SSID was seen in a scan and whose
// bit is not set in failed_mask, or -1.
int wc_wifi_pick(const wc_wifi_entry_t *candidates, int count, const char *const *seen,
                 size_t seen_count, uint32_t failed_mask);

// Display form of an SSID: printable ASCII kept, other bytes shown as '?',
// cut to max_chars with ".." when longer.
void wc_ssid_display(const char *ssid, size_t max_chars, char *out, size_t len);

// Wi-Fi page: one row per saved network, then "clear all" and "back".
typedef enum {
    WC_WP_NONE = 0,
    WC_WP_REDRAW,
    WC_WP_FORGET,      // delete network *index
    WC_WP_FORGET_ALL,
    WC_WP_BACK,
} wc_wp_action_t;

typedef struct {
    int selected;
    bool confirm;  // the next OK on the selected row deletes
} wc_wifi_page_t;

void wc_wifi_page_begin(wc_wifi_page_t *p);
int wc_wifi_page_rows(int count);  // count + 2
wc_wp_action_t wc_wifi_page_key(wc_wifi_page_t *p, int count, wc_key_t key, int *index);
