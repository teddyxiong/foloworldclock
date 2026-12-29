// main/wc_wifi_local.example.h -- template for an optional built-in Wi-Fi.
//
// Copy this file to main/wc_wifi_local.h (ignored by git) and fill in a
// 2.4 GHz network such as a phone hotspot. The world clock then tries it
// whenever the network saved through Bluetooth provisioning is unreachable.
// Without wc_wifi_local.h the firmware builds with no built-in network.
//
// Note: the credentials are compiled into the firmware image. Do not share
// build/FoloToy-AI-Passport-full.bin or its debug archive.
#pragma once

#define WC_PRESET_WIFI_SSID     "<ssid>"
#define WC_PRESET_WIFI_PASSWORD "<password>"
