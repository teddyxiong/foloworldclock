// main/wc_net.h -- Wi-Fi station, SNTP time sync and hotspot (SoftAP) provisioning.
//
// Up to three provisioned networks are kept in NVS (key "wclock/wifi"). The
// station scans, joins the highest-priority visible one (last connected first),
// then the optional built-in network (wc_wifi_local.h), and keeps retrying in
// the background. SNTP keeps the system clock (UTC) in sync.
//
// Provisioning opens the WPA2 hotspot "WorldClock" (password 12345678, see
// wc_portal_util.h) with a captive setup page at the hotspot address; it runs
// only while the provisioning page is open.
#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    WC_NET_OFF = 0,      // not started or start failed
    WC_NET_NO_CONFIG,    // no saved Wi-Fi
    WC_NET_CONNECTING,
    WC_NET_CONNECTED,    // got an IP address
    WC_NET_DISCONNECTED, // saved Wi-Fi unreachable, retrying
} wc_net_state_t;

// Which network the station is using (see wc_wifi_local.example.h).
typedef enum {
    WC_NET_SLOT_SAVED = 0,  // one of the networks saved through provisioning
    WC_NET_SLOT_PRESET,     // built-in network compiled from wc_wifi_local.h
} wc_net_slot_t;

typedef enum {
    WC_PROV_OFF = 0,
    WC_PROV_STARTING,
    WC_PROV_WAITING,     // hotspot up, no phone joined yet
    WC_PROV_PHONE,       // a phone joined the hotspot
    WC_PROV_CONNECTING,  // trying the network submitted on the setup page
    WC_PROV_SUCCESS,     // submitted network connected and saved
    WC_PROV_WIFI_FAILED, // submitted network did not connect
    WC_PROV_FAILED,      // hotspot or setup page could not start
} wc_prov_state_t;

// Requires an initialized NVS. Starts Wi-Fi + SNTP; safe to call once.
esp_err_t wc_net_start(void);
wc_net_state_t wc_net_state(void);
// Saved networks (up to WC_WIFI_MAX, added through provisioning).
int wc_net_saved_count(void);
bool wc_net_has_config(void);
// Copies up to max saved SSIDs in priority order; *connected = index in use or -1.
int wc_net_saved_ssids(char ssids[][33], int max, int *connected);
// Forget one saved network / all of them (blocking NVS writes; worker task only).
esp_err_t wc_net_forget(int index);
// True when the firmware has a built-in fallback network.
bool wc_net_has_preset(void);
wc_net_slot_t wc_net_slot(void);
// True after at least one successful SNTP sync since boot.
bool wc_net_time_synced(void);
esp_err_t wc_net_clear_config(void);

// Start/stop hotspot provisioning (blocking; run in a worker task).
esp_err_t wc_prov_start(void);
void wc_prov_stop(void);
wc_prov_state_t wc_prov_state(void);
// Hotspot name, password and setup-page address of the running provisioning.
void wc_prov_ap_info(char *ssid, size_t ssid_cap, char *password, size_t password_cap,
                     char *ip, size_t ip_cap);
