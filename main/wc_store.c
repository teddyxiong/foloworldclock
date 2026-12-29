// main/wc_store.c -- see wc_store.h.
#include "wc_store.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "wc_store";
static const char *NAMESPACE = "wclock";
static const char *KEY = "cfg";

static bool s_ready;

esp_err_t wc_store_init(void)
{
    if (s_ready) return ESP_OK;
    const esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        // Do not erase: the partition may hold data the user still wants.
        ESP_LOGE(TAG, "NVS 初始化失败: %s;未自动擦除", esp_err_to_name(err));
        return err;
    }
    s_ready = true;
    return ESP_OK;
}

esp_err_t wc_store_load(wc_config_t *cfg)
{
    wc_config_default(cfg);
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    uint8_t raw[32];
    size_t len = sizeof(raw);
    err = nvs_get_blob(handle, KEY, raw, &len);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    if (!wc_config_from_blob(raw, len, cfg)) {
        wc_config_default(cfg);
        return ESP_ERR_INVALID_VERSION;
    }
    return ESP_OK;
}

esp_err_t wc_store_save(const wc_config_t *cfg)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, KEY, cfg, sizeof(*cfg));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
