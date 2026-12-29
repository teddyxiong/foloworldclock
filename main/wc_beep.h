// main/wc_beep.h -- hourly chime player (ES8311 via the BSP), in its own task.
#pragma once

#include "esp_err.h"
#include <stdbool.h>

// Initializes audio, leaves the codec suspended and starts the chime task.
esp_err_t wc_beep_start(void);
// Zone whose local time decides the hour and quiet hours, and on/off.
void wc_beep_configure(int zone, bool enabled);
// Plays the chime once now (non-blocking), regardless of quiet hours.
void wc_beep_preview(void);
