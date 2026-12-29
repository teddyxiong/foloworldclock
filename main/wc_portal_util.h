// main/wc_portal_util.h -- helpers for hotspot (SoftAP) Wi-Fi setup: form decoding,
// Wi-Fi QR payload, JSON escaping, hotspot credentials and the captive DNS reply.
// Pure C (no ESP-IDF/LVGL) so it is covered by host tests.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Finds `key` in an application/x-www-form-urlencoded body and decodes its value
// ('+' -> space, %XX -> byte). False if missing, malformed, or longer than cap - 1.
bool wc_form_get(const char *body, const char *key, char *out, size_t cap);

// "WIFI:T:WPA;S:<ssid>;P:<password>;;" with \ ; , : " escaped. Phones join the
// network when they scan it. False if it does not fit.
bool wc_wifi_qr_text(const char *ssid, const char *password, char *out, size_t cap);

// Appends `in` as the body of a JSON string (no quotes). Escapes " \ and control
// bytes. Returns the length written, or 0 if it does not fit (out is then "").
size_t wc_json_escape(const char *in, char *out, size_t cap);

// Fixed setup hotspot, printed in the guide and shown on screen. WPA2 needs a
// password of at least 8 characters.
#define WC_AP_SSID "WorldClock"
#define WC_AP_PASSWORD "12345678"

// Builds the reply to a DNS query that points every A record at ipv4 (network
// byte order bytes a.b.c.d). Other query types get an empty NOERROR reply.
// Returns the reply length, or 0 for a packet that should be ignored.
size_t wc_dns_reply(const uint8_t *query, size_t len, const uint8_t ipv4[4], uint8_t *out,
                    size_t cap);
