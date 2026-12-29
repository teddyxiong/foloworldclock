// main/wc_portal_util.c -- see wc_portal_util.h.
#include "wc_portal_util.h"

#include <stdio.h>
#include <string.h>

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool wc_form_get(const char *body, const char *key, char *out, size_t cap)
{
    if (!body || !key || !out || cap == 0) return false;
    out[0] = '\0';
    const size_t key_len = strlen(key);
    const char *p = body;
    while (*p) {
        const char *end = strchr(p, '&');
        if (!end) end = p + strlen(p);
        if ((size_t)(end - p) > key_len && strncmp(p, key, key_len) == 0 && p[key_len] == '=') {
            size_t o = 0;
            for (const char *v = p + key_len + 1; v < end; v++) {
                char c = *v;
                if (c == '+') {
                    c = ' ';
                } else if (c == '%') {
                    if (end - v < 3) return false;
                    const int hi = hex_value(v[1]);
                    const int lo = hex_value(v[2]);
                    if (hi < 0 || lo < 0) return false;
                    c = (char)(hi * 16 + lo);
                    v += 2;
                }
                if (o + 1 >= cap) {
                    out[0] = '\0';
                    return false;
                }
                out[o++] = c;
            }
            out[o] = '\0';
            return true;
        }
        if (*end == '\0') break;
        p = end + 1;
    }
    return false;
}

static bool append_escaped(char *out, size_t cap, size_t *o, const char *s)
{
    for (; *s; s++) {
        const bool special = strchr("\\;,:\"", *s) != NULL;
        if (*o + (special ? 2 : 1) >= cap) return false;
        if (special) out[(*o)++] = '\\';
        out[(*o)++] = *s;
    }
    return true;
}

static bool append_raw(char *out, size_t cap, size_t *o, const char *s)
{
    const size_t n = strlen(s);
    if (*o + n >= cap) return false;
    memcpy(out + *o, s, n);
    *o += n;
    return true;
}

bool wc_wifi_qr_text(const char *ssid, const char *password, char *out, size_t cap)
{
    if (!ssid || !out || cap == 0) return false;
    size_t o = 0;
    const bool open = !password || password[0] == '\0';
    bool ok = append_raw(out, cap, &o, open ? "WIFI:T:nopass;S:" : "WIFI:T:WPA;S:") &&
              append_escaped(out, cap, &o, ssid) && append_raw(out, cap, &o, ";");
    if (ok && !open) {
        ok = append_raw(out, cap, &o, "P:") && append_escaped(out, cap, &o, password) &&
             append_raw(out, cap, &o, ";");
    }
    ok = ok && append_raw(out, cap, &o, ";");
    out[ok ? o : 0] = '\0';
    return ok;
}

size_t wc_json_escape(const char *in, char *out, size_t cap)
{
    if (!out || cap == 0) return 0;
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p; p++) {
        char tmp[8];
        const char *piece = tmp;
        if (*p == '"' || *p == '\\') {
            tmp[0] = '\\';
            tmp[1] = (char)*p;
            tmp[2] = '\0';
        } else if (*p < 0x20) {
            snprintf(tmp, sizeof(tmp), "\\u%04x", *p);
        } else {
            tmp[0] = (char)*p;
            tmp[1] = '\0';
        }
        const size_t n = strlen(piece);
        if (o + n >= cap) {
            out[0] = '\0';
            return 0;
        }
        memcpy(out + o, piece, n);
        o += n;
    }
    out[o] = '\0';
    return o;
}

#define DNS_HEADER_LEN 12

size_t wc_dns_reply(const uint8_t *query, size_t len, const uint8_t ipv4[4], uint8_t *out,
                    size_t cap)
{
    if (!query || !out || len < DNS_HEADER_LEN) return 0;
    if (query[2] & 0x80) return 0;                    // a response, not a query
    if (((query[2] >> 3) & 0x0F) != 0) return 0;      // only standard queries
    const unsigned qdcount = (unsigned)(query[4] << 8 | query[5]);
    if (qdcount != 1) return 0;

    // Walk the question name (labels only; no compression in a question).
    size_t p = DNS_HEADER_LEN;
    while (p < len && query[p] != 0) {
        if (query[p] & 0xC0) return 0;
        p += (size_t)query[p] + 1;
    }
    if (p + 5 > len) return 0;                        // zero byte + QTYPE + QCLASS
    const size_t question_end = p + 5;
    const unsigned qtype = (unsigned)(query[p + 1] << 8 | query[p + 2]);
    const unsigned qclass = (unsigned)(query[p + 3] << 8 | query[p + 4]);
    const bool answer = qtype == 1 && qclass == 1;    // A, IN

    const size_t total = question_end + (answer ? 16 : 0);
    if (total > cap) return 0;
    memcpy(out, query, question_end);
    out[2] = 0x84 | (query[2] & 0x01);                // QR, AA, keep RD
    out[3] = 0x00;                                    // NOERROR
    out[6] = 0;
    out[7] = answer ? 1 : 0;                          // ANCOUNT
    out[8] = out[9] = out[10] = out[11] = 0;          // NSCOUNT, ARCOUNT
    if (answer) {
        uint8_t *a = out + question_end;
        a[0] = 0xC0; a[1] = 0x0C;                     // pointer to the question name
        a[2] = 0x00; a[3] = 0x01;                     // TYPE A
        a[4] = 0x00; a[5] = 0x01;                     // CLASS IN
        a[6] = 0x00; a[7] = 0x00; a[8] = 0x00; a[9] = 0x3C;  // TTL 60 s
        a[10] = 0x00; a[11] = 0x04;
        memcpy(a + 12, ipv4, 4);
    }
    return total;
}
