# Development-only serial tools (screenshots, key injection): WC_DEVTOOLS=1 idf.py build
set(wc_dev_srcs "")
set(wc_dev_requires "")
if("$ENV{WC_DEVTOOLS}" STREQUAL "1")
    set(wc_dev_srcs "wc_devtools.c")
    set(wc_dev_requires "esp_driver_usb_serial_jtag")
endif()

idf_component_register(
    SRCS "main.c"
         ${wc_dev_srcs}
         "wc_time.c"
         "wc_holiday.c"
         "wc_lunar_data.c"
         "wc_settings.c"
         "wc_chime.c"
         "wc_wifi_list.c"
         "wc_beep.c"
         "wc_store.c"
         "wc_net.c"
         "wc_portal_util.c"
         "wc_i18n.c"
         "wc_ui.c"
    INCLUDE_DIRS "."
    REQUIRES bsp esp_event esp_http_server esp_netif esp_timer esp_wifi lwip nvs_flash
             ${wc_dev_requires}
    EMBED_FILES "portal.html"
)

target_sources(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/wc_font_cjk16.c"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/wc_font_seg56.c"
)

if("$ENV{WC_DEVTOOLS}" STREQUAL "1")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE WC_DEVTOOLS=1)
endif()

# English-default build for the overseas site: WC_DEFAULT_LANG=en idf.py build
if("$ENV{WC_DEFAULT_LANG}" STREQUAL "en")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE WC_DEFAULT_LANGUAGE_EN=1)
endif()
