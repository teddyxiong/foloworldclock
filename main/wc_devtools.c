// main/wc_devtools.c -- development-only serial tools (built when WC_DEVTOOLS=1).
//
// Line commands on the USB serial console:
//   k u | k d | k o | k l   press Up / Down / OK / long OK
//   shot                     dump the screen as RGB565 in 40-row bands:
//                              SHOT <w> <h> <band>
//                              B <y> <rows> <base64 RGB565 little-endian>
//                              SHOT_END
// The frame is captured band by band through the BSP capture hook, so no
// full-screen buffer is needed. Not part of release firmware.
#include "wc_devtools.h"

#include "bsp_display.h"
#include "bsp_display_capture.h"
#include "bsp_pins.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "wc_dev";

#define BAND_ROWS 40
#define BAND_BYTES (BSP_LCD_W * BAND_ROWS * 2)

static wc_devtools_key_fn_t s_post_key;
static uint8_t *s_band;
static volatile int32_t s_band_y;

// Runs in the LVGL render task: bounded copy of the rows inside the band.
static void capture_area(const bsp_display_capture_area_t *a)
{
    const int32_t y0 = a->y > s_band_y ? a->y : s_band_y;
    const int32_t y1 = (a->y + a->h) < (s_band_y + BAND_ROWS) ? (a->y + a->h) : (s_band_y + BAND_ROWS);
    for (int32_t y = y0; y < y1; y++) {
        const uint8_t *src = a->pixels + (size_t)(y - a->y) * a->stride;
        uint8_t *dst = s_band + ((size_t)(y - s_band_y) * BSP_LCD_W + (size_t)a->x) * 2;
        memcpy(dst, src, (size_t)a->w * 2);
    }
}

// The driver rejects a write larger than its TX buffer: send in chunks.
#define WRITE_CHUNK 1024

static void write_all(const char *data, size_t len)
{
    while (len > 0) {
        const size_t part = len < WRITE_CHUNK ? len : WRITE_CHUNK;
        const int n = usb_serial_jtag_write_bytes(data, part, portMAX_DELAY);
        if (n <= 0) return;
        data += n;
        len -= (size_t)n;
    }
}

static size_t base64(const uint8_t *in, size_t len, char *out)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < len; i += 3) {
        const uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < len ? (uint32_t)in[i + 1] << 8 : 0) |
                           (i + 2 < len ? in[i + 2] : 0);
        out[o++] = T[(v >> 18) & 63];
        out[o++] = T[(v >> 12) & 63];
        out[o++] = i + 1 < len ? T[(v >> 6) & 63] : '=';
        out[o++] = i + 2 < len ? T[v & 63] : '=';
    }
    return o;
}

static void shot(void)
{
    char *text = malloc(BAND_BYTES / 3 * 4 + 8);
    if (!text) {
        ESP_LOGE(TAG, "no memory for the screenshot");
        return;
    }
    // Other tasks' log lines would land inside the image lines: mute them.
    esp_log_level_set("*", ESP_LOG_NONE);
    char line[48];
    snprintf(line, sizeof(line), "SHOT %d %d %d\n", BSP_LCD_W, BSP_LCD_H, BAND_ROWS);
    write_all(line, strlen(line));
    // Bottom band first: the scrolling holiday rows sit near the bottom of each
    // card, so they are captured right after a page switch restarts them.
    const int32_t last = ((BSP_LCD_H - 1) / BAND_ROWS) * BAND_ROWS;
    for (int32_t y = last; y >= 0; y -= BAND_ROWS) {
        memset(s_band, 0, BAND_BYTES);
        if (!bsp_lvgl_lock(1000)) break;
        s_band_y = y;
        bsp_display_capture_begin(capture_area);
        lv_obj_invalidate(lv_screen_active());
        bsp_lvgl_unlock();
        vTaskDelay(pdMS_TO_TICKS(250));  // one full refresh delivers every area
        if (bsp_lvgl_lock(1000)) {
            bsp_display_capture_end();
            bsp_lvgl_unlock();
        }
        const int rows = (BSP_LCD_H - y) < BAND_ROWS ? (BSP_LCD_H - y) : BAND_ROWS;
        const size_t n = base64(s_band, (size_t)rows * BSP_LCD_W * 2, text);
        snprintf(line, sizeof(line), "B %d %d ", (int)y, rows);
        write_all(line, strlen(line));
        write_all(text, n);
        write_all("\n", 1);
    }
    write_all("SHOT_END\n", 9);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(text);
}

static void devtools_task(void *arg)
{
    (void)arg;
    char cmd[32];
    size_t len = 0;
    for (;;) {
        char c;
        if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) continue;
        if (c != '\n' && c != '\r') {
            if (len + 1 < sizeof(cmd)) cmd[len++] = c;
            continue;
        }
        cmd[len] = '\0';
        len = 0;
        if (strcmp(cmd, "shot") == 0) {
            shot();
        } else if (cmd[0] == 'k' && cmd[1] == ' ' && s_post_key) {
            const char k = cmd[2];
            if (k == 'u') s_post_key(WC_KEY_UP);
            if (k == 'd') s_post_key(WC_KEY_DOWN);
            if (k == 'o') s_post_key(WC_KEY_OK);
            if (k == 'l') s_post_key(WC_KEY_OK_LONG);
        }
    }
}

void wc_devtools_start(wc_devtools_key_fn_t post_key)
{
    s_post_key = post_key;
    s_band = heap_caps_malloc(BAND_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.tx_buffer_size = 4096;
    if (!s_band || usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
        ESP_LOGE(TAG, "devtools unavailable");
        return;
    }
    usb_serial_jtag_vfs_use_driver();
    xTaskCreate(devtools_task, "wc_dev", 4096, NULL, 3, NULL);
    ESP_LOGW(TAG, "development tools enabled (screenshot + key injection)");
}
