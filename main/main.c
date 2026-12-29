// main/main.c -- FoloToy AI Passport world clock (世界时钟).
//
// Shows 2 or 3 configurable time zones as seven-segment digital clocks with the
// local date, weekday and holidays (China incl. lunar calendar, Ireland).
// Time comes from SNTP over Wi-Fi; Wi-Fi is set up through a hotspot and web page.
//
// Keys on the clock page: UP/DOWN = brightness, OK = help, long OK = settings.
// Hourly chime: two beeps on the hour of zone 1, silent 22:00-07:00.
#include "wc_beep.h"
#include "wc_i18n.h"
#include "wc_net.h"
#include "wc_store.h"
#include "wc_ui.h"
#include "wc_wifi_list.h"
#ifdef WC_DEVTOOLS
#include "wc_devtools.h"
#endif

#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_pins.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "world_clock";

#define INPUT_QUEUE_DEPTH 8
#define LOCK_TIMEOUT_MS 500

// Queue item: a key press, or a request to open or leave provisioning. All go
// through the input task so provisioning start/stop stay serialized.
typedef enum {
    INPUT_KEY = 0,
    INPUT_SETUP,        // first boot without usable Wi-Fi: open provisioning
    INPUT_PROV_RETURN,  // provisioning succeeded: leave the page
} input_kind_t;

typedef struct {
    input_kind_t kind;
    wc_key_t key;
} input_t;

static QueueHandle_t s_input_queue;
static volatile bool s_input_ready;

// Runs on the shared esp_timer task: translate and enqueue only.
static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user)
{
    (void)user;
    if (!s_input_ready) return;
    input_t in = { .kind = INPUT_KEY };
    if (ev == BSP_BTN_LONG && btn == BSP_BTN_OK) {
        in.key = WC_KEY_OK_LONG;
    } else if (ev == BSP_BTN_CLICK) {
        in.key = btn == BSP_BTN_UP ? WC_KEY_UP : btn == BSP_BTN_DOWN ? WC_KEY_DOWN : WC_KEY_OK;
    } else {
        return;
    }
    (void)xQueueSend(s_input_queue, &in, 0);
}

#ifdef WC_DEVTOOLS
static void devtools_post_key(wc_key_t key)
{
    if (!s_input_queue) return;
    const input_t in = { .kind = INPUT_KEY, .key = key };
    (void)xQueueSend(s_input_queue, &in, 0);
}
#endif

// Called from the LVGL task by the provisioning page after success.
static void post_prov_return(void)
{
    if (!s_input_queue) return;
    const input_t in = { .kind = INPUT_PROV_RETURN };
    (void)xQueueSend(s_input_queue, &in, 0);
}

static void save_config(const wc_config_t *cfg)
{
    const esp_err_t err = wc_store_save(cfg);
    if (err != ESP_OK) ESP_LOGW(TAG, "保存设置失败: %s", esp_err_to_name(err));
}

// Performs the slow work requested by the UI outside the LVGL lock.
static void run_action(wc_ui_action_t action, const wc_config_t *cfg)
{
    switch (action) {
    case WC_UI_SAVE_CONFIG:
        save_config(cfg);
        wc_beep_configure(cfg->zones[0], cfg->chime != 0);
        break;
    case WC_UI_CHIME_PREVIEW:
        wc_beep_preview();
        break;
    case WC_UI_APPLY_BACKLIGHT:
        bsp_display_backlight((uint8_t)wc_brightness_percent(cfg->brightness));
        save_config(cfg);
        break;
    case WC_UI_PROV_START:
        ESP_LOGI(TAG, "进入热点配网, heap=%u largest=%u",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        (void)wc_prov_start();
        break;
    case WC_UI_PROV_STOP:
        wc_prov_stop();
        break;
    case WC_UI_CLEAR_WIFI:
    case WC_UI_WIFI_FORGET: {
        int index = -1;
        if (action == WC_UI_WIFI_FORGET && bsp_lvgl_lock(LOCK_TIMEOUT_MS)) {
            index = wc_ui_pending_index();
            bsp_lvgl_unlock();
        }
        const esp_err_t err = action == WC_UI_CLEAR_WIFI ? wc_net_clear_config()
                                                         : wc_net_forget(index);
        if (bsp_lvgl_lock(LOCK_TIMEOUT_MS)) {
            const wc_str_t ok = action == WC_UI_CLEAR_WIFI ? S_NOTICE_CLEARED : S_NOTICE_DELETED;
            wc_ui_settings_notice(wc_tr(err == ESP_OK ? ok : S_NOTICE_FAILED));
            bsp_lvgl_unlock();
        }
        break;
    }
    default:
        break;
    }
}

static void input_task(void *arg)
{
    (void)arg;
    input_t in;
    for (;;) {
        if (xQueueReceive(s_input_queue, &in, portMAX_DELAY) != pdTRUE) continue;
        if (!bsp_lvgl_lock(LOCK_TIMEOUT_MS)) continue;
        wc_ui_action_t action;
        switch (in.kind) {
        case INPUT_SETUP:
            action = wc_ui_first_run_setup();
            break;
        case INPUT_PROV_RETURN:
            action = wc_ui_prov_auto_return();
            break;
        default:
            action = wc_ui_key(in.key);
            break;
        }
        const wc_config_t cfg = *wc_ui_config();
        bsp_lvgl_unlock();
        run_action(action, &cfg);
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "世界时钟启动");

    wc_config_t cfg;
    const esp_err_t store_err = wc_store_init();
    const esp_err_t load_err = wc_store_load(&cfg);
    if (store_err == ESP_OK && load_err != ESP_OK) {
        ESP_LOGW(TAG, "读取设置失败，使用默认值: %s", esp_err_to_name(load_err));
    }

    if (bsp_display_init() != ESP_OK || !bsp_lvgl_init()) {
        ESP_LOGE(TAG, "显示/LVGL 初始化失败 (MOSI=%d SCLK=%d CS=%d DC=%d BL=%d)",
                 BSP_LCD_MOSI, BSP_LCD_SCLK, BSP_LCD_CS, BSP_LCD_DC, BSP_LCD_BL);
        return;
    }
    if (bsp_battery_init() != ESP_OK) {
        ESP_LOGW(TAG, "电量计不可用，不显示电量");
    }

    if (bsp_lvgl_lock(1000)) {
        wc_ui_set_auto_return_notify(post_prov_return);
        wc_ui_start(&cfg);
        bsp_lvgl_unlock();
    }
    bsp_display_backlight((uint8_t)wc_brightness_percent(cfg.brightness));

    s_input_queue = xQueueCreate(INPUT_QUEUE_DEPTH, sizeof(input_t));
    if (!s_input_queue ||
        xTaskCreate(input_task, "wc_input", 4096, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "按键任务创建失败");
    } else {
        const esp_err_t err = bsp_button_init(on_key, NULL);
        if (err == ESP_OK) {
            s_input_ready = true;
        } else {
            ESP_LOGE(TAG, "按键初始化失败: %s", esp_err_to_name(err));
        }
    }

#ifdef WC_DEVTOOLS
    wc_devtools_start(devtools_post_key);
#endif

    wc_beep_configure(cfg.zones[0], cfg.chime != 0);
    const esp_err_t beep_err = wc_beep_start();
    if (beep_err != ESP_OK) ESP_LOGW(TAG, "整点报时不可用: %s", esp_err_to_name(beep_err));

    if (store_err == ESP_OK) {
        const esp_err_t err = wc_net_start();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Wi-Fi 启动失败: %s", esp_err_to_name(err));
        } else if (s_input_queue && wc_wifi_needs_setup(wc_net_saved_count(), wc_net_has_preset())) {
            ESP_LOGI(TAG, "没有可用的 Wi-Fi，打开首次配网");
            const input_t setup = { .kind = INPUT_SETUP };
            (void)xQueueSend(s_input_queue, &setup, 0);
        }
    } else {
        ESP_LOGE(TAG, "NVS 不可用，Wi-Fi 未启动");
    }

    ESP_LOGI(TAG, "就绪: %d 个时区, heap=%u largest=%u", cfg.count,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}
