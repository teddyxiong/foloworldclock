// main/wc_store.h -- NVS persistence of the world-clock configuration.
#pragma once

#include "esp_err.h"
#include "wc_settings.h"

// Initializes NVS without erasing it. On failure the app runs with defaults.
esp_err_t wc_store_init(void);
// Loads the saved configuration or fills defaults; cfg is always valid afterwards.
esp_err_t wc_store_load(wc_config_t *cfg);
esp_err_t wc_store_save(const wc_config_t *cfg);
