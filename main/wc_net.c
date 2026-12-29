// main/wc_net.c -- see wc_net.h.
#include "wc_net.h"

#include "wc_i18n.h"
#include "wc_portal_util.h"
#include "wc_wifi_list.h"

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Optional built-in fallback network (git-ignored, see wc_wifi_local.example.h).
#if __has_include("wc_wifi_local.h")
#include "wc_wifi_local.h"
#endif

static const char *TAG = "wc_net";
static const char *NVS_NAMESPACE = "wclock";
static const char *NVS_KEY_WIFI = "wifi";

#define SCAN_RETRY_US (10LL * 1000 * 1000)  // nothing usable in range
#define NEXT_TRY_US (2LL * 1000 * 1000)     // after a failed or lost connection
#define SCAN_MAX 20

static volatile wc_net_state_t s_state = WC_NET_OFF;
static volatile wc_prov_state_t s_prov = WC_PROV_OFF;
static volatile bool s_synced;
static volatile bool s_got_ip;
static volatile bool s_reconnect_after_disconnect;
static volatile bool s_wifi_running;
static bool s_started;
static esp_netif_t *s_sta_netif;
static esp_timer_handle_t s_retry_timer;
static wifi_config_t s_sta_config;  // network submitted on the setup page

// Saved networks plus the optional built-in one, in priority order.
// s_lock guards s_list, s_cands, s_cand_count, s_current and s_failed.
static SemaphoreHandle_t s_lock;
static wc_wifi_list_t s_list;
static wc_wifi_entry_t s_cands[WC_WIFI_MAX + 1];
static int s_cand_count;
static int s_current = -1;          // candidate being tried or connected
static bool s_current_is_preset;
static uint32_t s_failed;           // candidates that failed since the last success
static wifi_ap_record_t s_records[SCAN_MAX];  // scan results (kept off small stacks)

// Hotspot provisioning (see the section at the end of this file).
#define PORTAL_MAX_APS 16
typedef struct {
    char ssid[WC_SSID_MAX + 1];
    int8_t rssi;
    bool locked;
} portal_ap_t;
static portal_ap_t s_portal_aps[PORTAL_MAX_APS];  // guarded by s_lock
static int s_portal_ap_count;
static volatile int s_ap_clients;

static bool prov_active(void)
{
    return s_prov != WC_PROV_OFF;
}

static bool has_preset(void)
{
#ifdef WC_PRESET_WIFI_SSID
    return WC_PRESET_WIFI_SSID[0] != '\0' && WC_PRESET_WIFI_SSID[0] != '<';
#else
    return false;
#endif
}

static void lock(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_lock);
}

// Caller holds s_lock.
static void rebuild_candidates(void)
{
    s_cand_count = 0;
    for (int i = 0; i < s_list.count; i++) s_cands[s_cand_count++] = s_list.items[i];
#ifdef WC_PRESET_WIFI_SSID
    if (has_preset() && wc_wifi_list_find(&s_list, WC_PRESET_WIFI_SSID) < 0) {
        wc_wifi_entry_t *e = &s_cands[s_cand_count++];
        memset(e, 0, sizeof(*e));
        strlcpy(e->ssid, WC_PRESET_WIFI_SSID, sizeof(e->ssid));
        strlcpy(e->password, WC_PRESET_WIFI_PASSWORD, sizeof(e->password));
    }
#endif
}

static void save_list(const wc_wifi_list_t *list)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, NVS_KEY_WIFI, list, sizeof(*list));
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "保存 Wi-Fi 列表失败: %s", esp_err_to_name(err));
}

static void load_list(void)
{
    wc_wifi_list_init(&s_list);
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return;
    wc_wifi_list_t stored;
    size_t len = sizeof(stored);
    const esp_err_t err = nvs_get_blob(handle, NVS_KEY_WIFI, &stored, &len);
    nvs_close(handle);
    if (err == ESP_OK && len == sizeof(stored) && wc_wifi_list_sanitize(&stored)) {
        s_list = stored;
    }
}

// Earlier firmware kept one provisioned network in the Wi-Fi driver's NVS.
// Move it into the list once, then erase the driver copy. Driver storage must
// still be WIFI_STORAGE_FLASH here.
static void migrate_driver_config(void)
{
    wifi_config_t cfg = { 0 };
    if (esp_wifi_get_config(WIFI_IF_STA, &cfg) != ESP_OK || cfg.sta.ssid[0] == '\0') return;
    char ssid[WC_SSID_MAX + 1] = { 0 };
    char password[WC_PASSWORD_MAX + 1] = { 0 };
    memcpy(ssid, cfg.sta.ssid, WC_SSID_MAX);
    memcpy(password, cfg.sta.password, WC_PASSWORD_MAX);
    if (wc_wifi_list_find(&s_list, ssid) < 0 && s_list.count < WC_WIFI_MAX) {
        wc_wifi_list_promote(&s_list, ssid, password);
        save_list(&s_list);
    }
    wifi_config_t empty = { 0 };
    esp_wifi_set_config(WIFI_IF_STA, &empty);
    memset(&cfg, 0, sizeof(cfg));
    memset(password, 0, sizeof(password));
    ESP_LOGI(TAG, "已迁移旧版保存的 Wi-Fi");
}

static void schedule(int64_t delay_us)
{
    if (!s_retry_timer || prov_active()) return;
    esp_timer_stop(s_retry_timer);
    esp_timer_start_once(s_retry_timer, delay_us);
}

static void start_scan(void)
{
    if (!s_wifi_running || prov_active() || s_got_ip) return;
    lock();
    const int count = s_cand_count;
    unlock();
    if (count == 0) {
        s_state = WC_NET_NO_CONFIG;
        return;
    }
    s_state = WC_NET_CONNECTING;
    wifi_scan_config_t scan = { 0 };
    if (esp_wifi_scan_start(&scan, false) != ESP_OK) schedule(SCAN_RETRY_US);
}

static void retry_cb(void *arg)
{
    (void)arg;
    start_scan();
}

// Scan finished outside provisioning: connect to the best visible candidate.
static void connect_best(void)
{
    uint16_t n = SCAN_MAX;
    if (esp_wifi_scan_get_ap_records(&n, s_records) != ESP_OK) n = 0;
    const char *seen[SCAN_MAX];
    for (uint16_t i = 0; i < n; i++) seen[i] = (const char *)s_records[i].ssid;

    wifi_config_t cfg = { 0 };
    lock();
    int pick = wc_wifi_pick(s_cands, s_cand_count, seen, n, s_failed);
    if (pick < 0 && s_failed) s_failed = 0;  // every visible one failed: start over later
    if (pick >= 0) {
        memcpy(cfg.sta.ssid, s_cands[pick].ssid, WC_SSID_MAX);
        memcpy(cfg.sta.password, s_cands[pick].password, WC_PASSWORD_MAX);
        cfg.sta.threshold.authmode =
            s_cands[pick].password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        s_current = pick;
        s_current_is_preset = pick >= s_list.count;
    }
    const int count = s_cand_count;
    unlock();

    if (pick < 0) {
        s_state = count ? WC_NET_DISCONNECTED : WC_NET_NO_CONFIG;
        schedule(SCAN_RETRY_US);
        return;
    }
    s_state = WC_NET_CONNECTING;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (err == ESP_OK) err = esp_wifi_connect();
    memset(&cfg, 0, sizeof(cfg));
    if (err != ESP_OK) schedule(NEXT_TRY_US);
}

// Scan finished during provisioning: keep the networks for the setup page.
static void capture_portal_list(void)
{
    uint16_t n = SCAN_MAX;
    if (esp_wifi_scan_get_ap_records(&n, s_records) != ESP_OK) n = 0;
    portal_ap_t found[PORTAL_MAX_APS];
    int count = 0;
    for (uint16_t i = 0; i < n; i++) {
        const char *ssid = (const char *)s_records[i].ssid;
        if (ssid[0] == '\0') continue;  // hidden network
        int at = -1;
        for (int k = 0; k < count; k++) {
            if (strncmp(found[k].ssid, ssid, WC_SSID_MAX) == 0) at = k;
        }
        if (at >= 0) {
            if (s_records[i].rssi > found[at].rssi) found[at].rssi = s_records[i].rssi;
            continue;
        }
        if (count == PORTAL_MAX_APS) continue;
        memset(&found[count], 0, sizeof(found[count]));
        memcpy(found[count].ssid, ssid, WC_SSID_MAX);
        found[count].rssi = s_records[i].rssi;
        found[count].locked = s_records[i].authmode != WIFI_AUTH_OPEN;
        count++;
    }
    // Strongest first.
    for (int i = 1; i < count; i++) {
        portal_ap_t v = found[i];
        int j = i - 1;
        while (j >= 0 && found[j].rssi < v.rssi) {
            found[j + 1] = found[j];
            j--;
        }
        found[j + 1] = v;
    }
    lock();
    memcpy(s_portal_aps, found, sizeof(found[0]) * (size_t)count);
    s_portal_ap_count = count;
    unlock();
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    if (id == WIFI_EVENT_STA_START) {
        s_wifi_running = true;
        start_scan();
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = data;
        ESP_LOGW(TAG, "Wi-Fi 断开, reason=%u", event->reason);
        const bool was_connected = s_got_ip;
        s_got_ip = false;
        if (s_reconnect_after_disconnect) {
            s_reconnect_after_disconnect = false;
            s_state = WC_NET_CONNECTING;
            esp_wifi_connect();
            return;
        }
        if (s_prov == WC_PROV_CONNECTING) s_prov = WC_PROV_WIFI_FAILED;
        lock();
        if (!prov_active() && !was_connected && s_current >= 0 && s_current < 32) {
            s_failed |= 1u << s_current;  // try the next network first
        }
        s_current = -1;
        const int count = s_cand_count;
        unlock();
        s_state = count ? WC_NET_DISCONNECTED : WC_NET_NO_CONFIG;
        schedule(NEXT_TRY_US);
    } else if (id == WIFI_EVENT_SCAN_DONE) {
        if (prov_active()) {
            capture_portal_list();
        } else {
            connect_best();
        }
    } else if (id == WIFI_EVENT_AP_STACONNECTED) {
        s_ap_clients++;
        if (s_prov == WC_PROV_WAITING) s_prov = WC_PROV_PHONE;
    } else if (id == WIFI_EVENT_AP_STADISCONNECTED) {
        if (s_ap_clients > 0) s_ap_clients--;
        if (s_ap_clients == 0 && s_prov == WC_PROV_PHONE) s_prov = WC_PROV_WAITING;
    }
}

static void ip_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    (void)data;
    if (id != IP_EVENT_STA_GOT_IP) return;
    ESP_LOGI(TAG, "Wi-Fi 已连接，开始对时");
    s_got_ip = true;
    s_state = WC_NET_CONNECTED;
    if (s_retry_timer) esp_timer_stop(s_retry_timer);

    // A network submitted on the setup page is saved only now that it works; a network
    // already in the list moves to the front (it was the last one to connect).
    bool changed = false;
    wc_wifi_list_t copy;
    lock();
    s_failed = 0;
    if (s_prov == WC_PROV_CONNECTING) {
        char ssid[WC_SSID_MAX + 1] = { 0 };
        char password[WC_PASSWORD_MAX + 1] = { 0 };
        memcpy(ssid, s_sta_config.sta.ssid, WC_SSID_MAX);
        memcpy(password, s_sta_config.sta.password, WC_PASSWORD_MAX);
        changed = wc_wifi_list_promote(&s_list, ssid, password);
        memset(password, 0, sizeof(password));
        s_current = 0;
        s_current_is_preset = false;
    } else if (s_current >= 0 && !s_current_is_preset && s_current < s_list.count) {
        const wc_wifi_entry_t e = s_list.items[s_current];
        changed = wc_wifi_list_promote(&s_list, e.ssid, e.password);
        s_current = 0;
    }
    if (changed) rebuild_candidates();
    copy = s_list;
    unlock();
    if (changed) save_list(&copy);
    memset(&copy, 0, sizeof(copy));

    esp_netif_sntp_start();
    if (s_prov == WC_PROV_CONNECTING) s_prov = WC_PROV_SUCCESS;
}

static void sntp_synced(struct timeval *tv)
{
    (void)tv;
    s_synced = true;
    ESP_LOGI(TAG, "SNTP 对时完成");
}

esp_err_t wc_net_start(void)
{
    if (s_started) return ESP_OK;
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (!s_sta_netif) return ESP_ERR_NO_MEM;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init);
    if (err != ESP_OK) return err;
    err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event,
                                              NULL, NULL);
    if (err == ESP_OK) {
        err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_event,
                                                  NULL, NULL);
    }
    if (err != ESP_OK) return err;

    const esp_timer_create_args_t retry = { .callback = retry_cb, .name = "wc_wifi_retry" };
    err = esp_timer_create(&retry, &s_retry_timer);
    if (err != ESP_OK) return err;

    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        3, ESP_SNTP_SERVER_LIST("ntp.aliyun.com", "pool.ntp.org", "time.windows.com"));
    sntp.wait_for_sync = false;
    sntp.sync_cb = sntp_synced;
    err = esp_netif_sntp_init(&sntp);
    if (err != ESP_OK) return err;

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) return err;
    load_list();
    migrate_driver_config();
    lock();
    rebuild_candidates();
    unlock();
    // The list lives in our own NVS key; the driver only ever holds RAM copies.
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err == ESP_OK) err = esp_wifi_start();
    if (err != ESP_OK) return err;
    s_started = true;
    return ESP_OK;
}

wc_net_state_t wc_net_state(void)
{
    return s_state;
}

int wc_net_saved_count(void)
{
    if (!s_lock) return 0;
    lock();
    const int n = s_list.count;
    unlock();
    return n;
}

bool wc_net_has_config(void)
{
    return wc_net_saved_count() > 0;
}

bool wc_net_has_preset(void)
{
    return has_preset();
}

wc_net_slot_t wc_net_slot(void)
{
    return s_current_is_preset ? WC_NET_SLOT_PRESET : WC_NET_SLOT_SAVED;
}

int wc_net_saved_ssids(char ssids[][WC_SSID_MAX + 1], int max, int *connected)
{
    if (connected) *connected = -1;
    if (!s_lock) return 0;
    lock();
    int n = s_list.count < max ? s_list.count : max;
    for (int i = 0; i < n; i++) memcpy(ssids[i], s_list.items[i].ssid, WC_SSID_MAX + 1);
    if (connected && s_got_ip && !s_current_is_preset && s_current < n) *connected = s_current;
    unlock();
    return n;
}

bool wc_net_time_synced(void)
{
    return s_synced;
}

esp_err_t wc_net_forget(int index)
{
    if (!s_started) return ESP_ERR_INVALID_STATE;
    wc_wifi_list_t copy;
    bool drop_link = false;
    lock();
    if (!wc_wifi_list_remove(&s_list, index)) {
        unlock();
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_current_is_preset && s_current == index) {
        drop_link = true;
        s_current = -1;
    } else if (!s_current_is_preset && s_current > index) {
        s_current--;
    }
    s_failed = 0;
    rebuild_candidates();
    copy = s_list;
    unlock();
    save_list(&copy);
    memset(&copy, 0, sizeof(copy));
    ESP_LOGI(TAG, "已删除一个保存的 Wi-Fi");
    if (drop_link) esp_wifi_disconnect();  // the disconnect handler rescans
    return ESP_OK;
}

esp_err_t wc_net_clear_config(void)
{
    if (!s_started) return ESP_ERR_INVALID_STATE;
    if (s_retry_timer) esp_timer_stop(s_retry_timer);
    wc_wifi_list_t empty;
    wc_wifi_list_init(&empty);
    lock();
    const bool on_saved = !s_current_is_preset;
    s_list = empty;
    s_failed = 0;
    rebuild_candidates();
    unlock();
    save_list(&empty);
    memset(&s_sta_config, 0, sizeof(s_sta_config));
    ESP_LOGI(TAG, "已清除全部保存的 Wi-Fi");
    if (on_saved) {
        esp_wifi_disconnect();  // the disconnect handler rescans (built-in network)
    }
    if (!s_got_ip) start_scan();
    return ESP_OK;
}

// ---------------------------------------------------------------------------
// Hotspot provisioning: the device opens the fixed WPA2 hotspot WC_AP_SSID /
// WC_AP_PASSWORD, also shown on screen as a Wi-Fi QR code. A phone that joins is sent
// to the setup page by a catch-all DNS reply, the DHCP captive-portal option
// (114) and 404 redirects. The page posts the home network to /connect.
// ---------------------------------------------------------------------------

#define AP_MAX_CLIENTS 4
#define AP_CHANNEL 1
#define DNS_PORT 53
#define FORM_MAX 400
#define SCAN_JSON_MAX 2048

extern const char portal_html_start[] asm("_binary_portal_html_start");
extern const char portal_html_end[] asm("_binary_portal_html_end");

static esp_netif_t *s_ap_netif;
static httpd_handle_t s_httpd;
static TaskHandle_t s_dns_task;
static volatile bool s_dns_run;
static SemaphoreHandle_t s_dns_done;
static uint8_t s_ap_ip[4];
static char s_ap_ip_text[16];
static char s_portal_uri[32];  // DHCP option 114 keeps this pointer
static char s_ap_ssid[24];
static char s_ap_password[12];

static void request_wifi_connect(void)
{
    if (s_retry_timer) esp_timer_stop(s_retry_timer);
    s_prov = WC_PROV_CONNECTING;
    s_state = WC_NET_CONNECTING;
    if (s_got_ip) {
        s_reconnect_after_disconnect = true;
        if (esp_wifi_disconnect() == ESP_OK) return;
        s_reconnect_after_disconnect = false;
    }
    if (esp_wifi_connect() != ESP_OK) {
        // Probably still connecting elsewhere: restart the attempt.
        s_reconnect_after_disconnect = true;
        if (esp_wifi_disconnect() != ESP_OK) {
            s_reconnect_after_disconnect = false;
            s_prov = WC_PROV_WIFI_FAILED;
        }
    }
}

static void dns_task(void *arg)
{
    (void)arg;
    static uint8_t query[256];
    static uint8_t reply[300];
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock >= 0) {
        struct sockaddr_in addr = { 0 };
        addr.sin_family = AF_INET;
        addr.sin_port = htons(DNS_PORT);
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        const struct timeval timeout = { .tv_sec = 0, .tv_usec = 500 * 1000 };
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            while (s_dns_run) {
                struct sockaddr_in from;
                socklen_t from_len = sizeof(from);
                const int n = recvfrom(sock, query, sizeof(query), 0, (struct sockaddr *)&from,
                                       &from_len);
                if (n <= 0) continue;
                const size_t len = wc_dns_reply(query, (size_t)n, s_ap_ip, reply, sizeof(reply));
                if (len) sendto(sock, reply, len, 0, (struct sockaddr *)&from, from_len);
            }
        } else {
            ESP_LOGE(TAG, "DNS 端口绑定失败");
        }
        close(sock);
    }
    xSemaphoreGive(s_dns_done);
    vTaskDelete(NULL);
}

static esp_err_t send_json(httpd_req_t *req, const char *json)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t root_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, portal_html_start, portal_html_end - portal_html_start);
}

static esp_err_t scan_get(httpd_req_t *req)
{
    char query[32];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
        strstr(query, "refresh=1")) {
        wifi_scan_config_t scan = { 0 };
        esp_wifi_scan_start(&scan, false);  // the page reloads the list later
        return send_json(req, "{\"aps\":[]}");
    }
    char *json = malloc(SCAN_JSON_MAX);
    if (!json) return httpd_resp_send_500(req);
    size_t o = (size_t)snprintf(json, SCAN_JSON_MAX, "{\"aps\":[");
    lock();
    for (int i = 0; i < s_portal_ap_count; i++) {
        char name[WC_SSID_MAX * 6 + 1];
        if (!wc_json_escape(s_portal_aps[i].ssid, name, sizeof(name))) continue;
        const int n = snprintf(json + o, SCAN_JSON_MAX - o, "%s{\"s\":\"%s\",\"r\":%d,\"l\":%d}",
                               o > 8 ? "," : "", name, s_portal_aps[i].rssi,
                               s_portal_aps[i].locked ? 1 : 0);
        if (n < 0 || (size_t)n >= SCAN_JSON_MAX - o - 3) break;
        o += (size_t)n;
    }
    unlock();
    snprintf(json + o, SCAN_JSON_MAX - o, "]}");
    const esp_err_t err = send_json(req, json);
    free(json);
    return err;
}

static esp_err_t status_get(httpd_req_t *req)
{
    const char *state = "waiting";
    switch (s_prov) {
    case WC_PROV_CONNECTING: state = "connecting"; break;
    case WC_PROV_SUCCESS: state = "success"; break;
    case WC_PROV_WIFI_FAILED: state = "failed"; break;
    default: break;
    }
    char json[64];
    snprintf(json, sizeof(json), "{\"state\":\"%s\",\"lang\":\"%s\"}", state,
             wc_i18n_lang() == WC_LANG_EN ? "en" : "zh");
    return send_json(req, json);
}

// The setup page shows this text; it follows the device language.
static esp_err_t reply_error(httpd_req_t *req, const char *zh, const char *en)
{
    httpd_resp_set_status(req, "400 Bad Request");
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(req, wc_i18n_lang() == WC_LANG_EN ? en : zh);
}

static esp_err_t connect_post(httpd_req_t *req)
{
    if (req->content_len == 0 || req->content_len > FORM_MAX) {
        return reply_error(req, "请求内容无效，请刷新页面后重试。",  // glyph-check: ignore
                           "Invalid request, please reload the page.");
    }
    char body[FORM_MAX + 1];
    size_t got = 0;
    while (got < req->content_len) {
        const int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0) return ESP_FAIL;
        got += (size_t)n;
    }
    body[got] = '\0';
    char ssid[WC_SSID_MAX + 1];
    char password[WC_PASSWORD_MAX + 1];
    const bool ok = wc_form_get(body, "ssid", ssid, sizeof(ssid)) &&
                    wc_form_get(body, "password", password, sizeof(password));
    memset(body, 0, sizeof(body));
    if (!ok || ssid[0] == '\0') {
        memset(password, 0, sizeof(password));
        return reply_error(req, "Wi-Fi 名称无效（最多 32 个字节）。",  // glyph-check: ignore
                           "Invalid Wi-Fi name (32 bytes at most).");
    }
    const size_t pw_len = strlen(password);
    if (pw_len > 0 && pw_len < 8) {
        memset(password, 0, sizeof(password));
        return reply_error(req, "密码至少 8 位；没有密码的网络请留空。",  // glyph-check: ignore
                           "The password needs at least 8 characters; leave it empty for an open network.");
    }
    if (s_prov == WC_PROV_CONNECTING) {
        memset(password, 0, sizeof(password));
        return reply_error(req, "正在连接中，请稍候。",  // glyph-check: ignore
                           "Already connecting, please wait.");
    }
    memset(&s_sta_config, 0, sizeof(s_sta_config));
    memcpy(s_sta_config.sta.ssid, ssid, strlen(ssid));
    memcpy(s_sta_config.sta.password, password, pw_len);
    s_sta_config.sta.threshold.authmode = pw_len ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    memset(password, 0, sizeof(password));
    esp_wifi_set_config(WIFI_IF_STA, &s_sta_config);
    ESP_LOGI(TAG, "网页提交了新的 Wi-Fi，开始连接");
    request_wifi_connect();
    return send_json(req, "{\"ok\":true}");
}

// Everything else (including phones' captive-portal probes) goes to the setup page.
static esp_err_t redirect_404(httpd_req_t *req, httpd_err_code_t code)
{
    (void)code;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", s_portal_uri);
    // iOS needs a body to recognise a captive portal.
    return httpd_resp_sendstr(req, "Redirect to the setup page");
}

static void portal_stop(void)
{
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    if (s_dns_task) {
        s_dns_run = false;
        xSemaphoreTake(s_dns_done, pdMS_TO_TICKS(2000));
        s_dns_task = NULL;
    }
    if (s_dns_done) {
        vSemaphoreDelete(s_dns_done);
        s_dns_done = NULL;
    }
}

static esp_err_t portal_start(void)
{
    esp_netif_ip_info_t ip;
    esp_err_t err = esp_netif_get_ip_info(s_ap_netif, &ip);
    if (err != ESP_OK) return err;
    memcpy(s_ap_ip, &ip.ip.addr, 4);  // network byte order
    snprintf(s_ap_ip_text, sizeof(s_ap_ip_text), "%u.%u.%u.%u", s_ap_ip[0], s_ap_ip[1],
             s_ap_ip[2], s_ap_ip[3]);
    snprintf(s_portal_uri, sizeof(s_portal_uri), "http://%s/", s_ap_ip_text);

    // DHCP option 114 lets newer phones open the page without probing.
    esp_netif_dhcps_stop(s_ap_netif);
    esp_netif_dhcps_option(s_ap_netif, ESP_NETIF_OP_SET, ESP_NETIF_CAPTIVEPORTAL_URI,
                           s_portal_uri, strlen(s_portal_uri));
    esp_netif_dhcps_start(s_ap_netif);

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.stack_size = 6144;
    err = httpd_start(&s_httpd, &config);
    if (err != ESP_OK) return err;
    const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = root_get },
        { .uri = "/scan", .method = HTTP_GET, .handler = scan_get },
        { .uri = "/status", .method = HTTP_GET, .handler = status_get },
        { .uri = "/connect", .method = HTTP_POST, .handler = connect_post },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_httpd, &uris[i]);
    }
    httpd_register_err_handler(s_httpd, HTTPD_404_NOT_FOUND, redirect_404);

    s_dns_done = xSemaphoreCreateBinary();
    if (!s_dns_done) return ESP_ERR_NO_MEM;
    s_dns_run = true;
    if (xTaskCreate(dns_task, "wc_dns", 3072, NULL, 5, &s_dns_task) != pdPASS) {
        s_dns_run = false;
        s_dns_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t wc_prov_start(void)
{
    if (!s_started) return ESP_ERR_INVALID_STATE;
    if (prov_active()) return ESP_OK;
    s_prov = WC_PROV_STARTING;
    s_ap_clients = 0;
    if (s_retry_timer) esp_timer_stop(s_retry_timer);
    esp_wifi_scan_stop();
    memset(&s_sta_config, 0, sizeof(s_sta_config));
    lock();
    s_portal_ap_count = 0;
    unlock();

    esp_err_t err = ESP_OK;
    if (!s_ap_netif) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
        if (!s_ap_netif) err = ESP_ERR_NO_MEM;
    }
    if (err == ESP_OK) {
        snprintf(s_ap_ssid, sizeof(s_ap_ssid), "%s", WC_AP_SSID);
        snprintf(s_ap_password, sizeof(s_ap_password), "%s", WC_AP_PASSWORD);
        wifi_config_t ap = { 0 };
        memcpy(ap.ap.ssid, s_ap_ssid, strlen(s_ap_ssid));
        ap.ap.ssid_len = (uint8_t)strlen(s_ap_ssid);
        memcpy(ap.ap.password, s_ap_password, strlen(s_ap_password));
        ap.ap.channel = AP_CHANNEL;
        ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
        ap.ap.max_connection = AP_MAX_CLIENTS;
        err = esp_wifi_set_mode(WIFI_MODE_APSTA);
        if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    }
    if (err == ESP_OK) err = portal_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "热点配网启动失败: %s", esp_err_to_name(err));
        portal_stop();
        esp_wifi_set_mode(WIFI_MODE_STA);
        s_prov = WC_PROV_FAILED;
        return err;
    }
    wifi_scan_config_t scan = { 0 };
    esp_wifi_scan_start(&scan, false);  // list for the setup page
    s_prov = WC_PROV_WAITING;
    ESP_LOGI(TAG, "热点配网已开启: %s", s_ap_ssid);
    return ESP_OK;
}

void wc_prov_stop(void)
{
    if (!prov_active()) return;
    esp_wifi_scan_stop();
    portal_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    s_prov = WC_PROV_OFF;
    s_ap_clients = 0;
    memset(s_ap_password, 0, sizeof(s_ap_password));
    memset(&s_sta_config, 0, sizeof(s_sta_config));
    ESP_LOGI(TAG, "热点配网已关闭");
    if (!s_got_ip) schedule(NEXT_TRY_US);
}

wc_prov_state_t wc_prov_state(void)
{
    return s_prov;
}

void wc_prov_ap_info(char *ssid, size_t ssid_cap, char *password, size_t password_cap,
                     char *ip, size_t ip_cap)
{
    if (ssid && ssid_cap) snprintf(ssid, ssid_cap, "%s", s_ap_ssid);
    if (password && password_cap) snprintf(password, password_cap, "%s", s_ap_password);
    if (ip && ip_cap) snprintf(ip, ip_cap, "%s", s_ap_ip_text);
}
