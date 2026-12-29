// main/wc_devtools.h -- development-only serial tools; see wc_devtools.c.
// Compiled only when the build environment sets WC_DEVTOOLS=1.
#pragma once

#include "wc_settings.h"

typedef void (*wc_devtools_key_fn_t)(wc_key_t key);

// Starts the serial command task. post_key queues a key like a real press.
void wc_devtools_start(wc_devtools_key_fn_t post_key);
