// main/wc_ui.h -- world-clock pages: clock, settings and Bluetooth provisioning.
//
// Every function must be called from the LVGL task or with bsp_lvgl_lock() held.
// wc_ui_key() only changes the UI; slow work it requests is returned as an action
// that the caller performs outside the LVGL lock.
#pragma once

#include "wc_settings.h"

typedef enum {
    WC_UI_NONE = 0,
    WC_UI_SAVE_CONFIG,     // persist wc_ui_config()
    WC_UI_APPLY_BACKLIGHT, // set backlight from wc_ui_config()->brightness and persist
    WC_UI_PROV_START,
    WC_UI_PROV_STOP,
    WC_UI_CLEAR_WIFI,      // forget every saved network
    WC_UI_WIFI_FORGET,     // forget saved network wc_ui_pending_index()
    WC_UI_CHIME_PREVIEW,   // play the hourly chime once
} wc_ui_action_t;

void wc_ui_start(const wc_config_t *cfg);
wc_ui_action_t wc_ui_key(wc_key_t key);
const wc_config_t *wc_ui_config(void);
// Show a short message on the settings or Wi-Fi page (for example after deleting).
void wc_ui_settings_notice(const char *text);
int wc_ui_pending_index(void);
// Opens Bluetooth provisioning when the clock page is showing (first boot with
// no usable Wi-Fi). Returns WC_UI_PROV_START, or WC_UI_NONE if not on the clock.
wc_ui_action_t wc_ui_first_run_setup(void);

// After a successful setup the provisioning page calls `notify` (from the LVGL
// task); the owner then calls wc_ui_prov_auto_return() from its input task,
// which leaves the page and returns WC_UI_PROV_STOP (or WC_UI_NONE if the user
// already left).
typedef void (*wc_ui_notify_t)(void);
void wc_ui_set_auto_return_notify(wc_ui_notify_t notify);
wc_ui_action_t wc_ui_prov_auto_return(void);
