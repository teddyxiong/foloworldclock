// main/wc_i18n.h -- user-visible text in Chinese and English.
// Pure C (no ESP-IDF/LVGL) so the table is covered by host tests.
//
// English text must stay printable ASCII: the bundled font covers ASCII plus
// the Chinese characters listed in assets/fonts/wc_font_cjk16_chars.txt.
// Format strings must take the same conversions in the same order in both
// languages (checked by the host test).
#pragma once

#include "wc_time.h"  // wc_lang_t

#define WC_I18N_STRINGS(X)                                                              \
    X(S_STATUS_NO_WIFI, "未配网，长按确定", "No Wi-Fi, hold OK")                          \
    X(S_STATUS_CONNECTING, "正在连接 Wi-Fi", "Connecting Wi-Fi")                          \
    X(S_STATUS_HOTSPOT_SYNCED, "手机热点 已对时", "Hotspot, synced")                       \
    X(S_STATUS_HOTSPOT_SYNCING, "手机热点 对时中", "Hotspot, syncing")                     \
    X(S_STATUS_SYNCED, "已联网对时", "Online, synced")                                     \
    X(S_STATUS_SYNCING, "正在对时", "Syncing time")                                        \
    X(S_STATUS_WIFI_LOST, "Wi-Fi 已断开", "Wi-Fi lost")                                    \
    X(S_STATUS_RECONNECTING, "Wi-Fi 重连中", "Reconnecting")                               \
    X(S_STATUS_OFFLINE, "网络不可用", "Network off")                                       \
    X(S_BRIGHTNESS, "亮度 %d%%", "Brightness %d%%")                                        \
    X(S_WAITING_SYNC, "等待联网对时", "Waiting for time sync")                             \
    X(S_HOLIDAY_TOMORROW, "明天是%s", "Tomorrow: %s")                                      \
    X(S_HOLIDAY_IN_DAYS, "%s还有%d天", "%s in %d days")                                    \
    X(S_CLOCK_HINT, "确定 功能说明　长按 设置", "OK: help   Hold: settings")             \
    X(S_TITLE_SETTINGS, "设置", "Settings")                                                \
    X(S_ITEM_ZONE1, "时区 1", "Zone 1")                                                    \
    X(S_ITEM_ZONE2, "时区 2", "Zone 2")                                                    \
    X(S_ITEM_CHIME, "整点报时", "Chime")                                                   \
    X(S_ITEM_LANGUAGE, "语言", "Language")                                                 \
    X(S_ITEM_PROVISION, "热点配网", "Wi-Fi setup")                                         \
    X(S_ITEM_WIFI, "Wi-Fi 管理", "Saved Wi-Fi")                                            \
    X(S_ITEM_BACK, "保存并返回", "Save and back")                                          \
    X(S_LANG_NAME, "中文", "English")                                                      \
    X(S_CHIME_ON, "开 · 夜间静音", "On, quiet 22-7")                                        \
    X(S_CHIME_OFF, "关", "Off")                                                            \
    X(S_SAVED_COUNT, "已存 %d 个", "%d saved")                                             \
    X(S_HOTSPOT_ONLY, "仅手机热点", "Hotspot only")                                        \
    X(S_NOT_SET, "未配网", "Not set")                                                      \
    X(S_HINT_EDIT_ZONE, "上/下 切换城市\n确定 完成", "Up/Down: change city\nOK: done")       \
    X(S_HINT_SETTINGS, "上/下 选择　确定 修改\n长按确定 保存并返回",                          \
      "Up/Down: select\nOK: change   Hold: save")                               \
    X(S_TITLE_WIFI, "Wi-Fi 管理", "Saved Wi-Fi")                                           \
    X(S_CONFIRM_DELETE, "再按确定删除", "OK again")                                \
    X(S_CONNECTED, "已连接", "Connected")                                                  \
    X(S_DELETE_ALL, "全部清除", "Delete all")                                              \
    X(S_CONFIRM_CLEAR, "再按确定清除", "OK again")                                  \
    X(S_BACK, "返回", "Back")                                                              \
    X(S_WIFI_EMPTY, "还没有保存的 Wi-Fi\n请用热点配网添加，最多 3 个",                        \
      "No saved Wi-Fi yet\nAdd up to 3 with Wi-Fi setup")                                  \
    X(S_WIFI_PRESET, "另有内置热点（不可删除）", "Plus a built-in hotspot")               \
    X(S_WIFI_INFO, "最多保存 3 个\n优先连接最近用过的", "Up to 3 networks\nLast used is tried first") \
    X(S_HINT_WIFI, "上/下 选择　确定 删除\n长按确定 返回",                                    \
      "Up/Down: select\nOK: delete   Hold: back")                                        \
    X(S_NOTICE_CLEARED, "已清除全部 Wi-Fi", "All Wi-Fi deleted")                           \
    X(S_NOTICE_DELETED, "已删除", "Deleted")                                               \
    X(S_NOTICE_FAILED, "操作失败", "Failed")                                               \
    X(S_PROV_TITLE_FIRST, "首次使用：热点配网", "Welcome: Wi-Fi setup")                    \
    X(S_PROV_TITLE, "热点配网", "Wi-Fi setup")                                             \
    X(S_PROV_INFO, "热点 %s\n密码 %s\n或浏览器打开 %s", "Wi-Fi %s\nPassword %s\nor open %s") \
    X(S_PROV_STARTING, "正在开启热点", "Starting hotspot")                                 \
    X(S_PROV_WAITING, "请用手机相机扫码", "Scan with phone camera")                        \
    X(S_PROV_PHONE, "手机已连接，请在网页中配网", "Phone joined, use the page")              \
    X(S_PROV_CONNECTING, "正在连接 Wi-Fi", "Connecting to Wi-Fi")                          \
    X(S_PROV_SUCCESS, "配网成功，即将自动返回", "Done! Going back...")                      \
    X(S_PROV_WIFI_FAILED, "连接失败，请检查密码重试", "Failed, check password")              \
    X(S_PROV_FAILED, "热点开启失败，请返回重试", "Hotspot failed, retry")                    \
    X(S_HINT_SKIP, "长按确定 跳过", "Hold OK: skip")                                       \
    X(S_HINT_BACK, "长按确定 返回", "Hold OK: back")                                       \
    X(S_HELP_TITLE, "功能说明", "Help")                                                    \
    X(S_HELP_HINT, "上/下 滚动　确定 返回", "Up/Down: scroll   OK: back")                   \
    X(S_HELP_TEXT,                                                                       \
      "【按键】\n"                                                                        \
      "· 短按确定：打开本说明\n"                                                           \
      "· 长按确定：进入设置\n"                                                             \
      "· 上/下：调节屏幕亮度\n"                                                            \
      "\n【连接 Wi-Fi】\n"                                                                \
      "· 首次开机会自动打开热点配网；以后可在设置中选择“热点配网”\n"                         \
      "· 设备会开热点 WorldClock，密码 12345678，屏幕上同时显示二维码\n"                    \
      "· 用手机相机扫码即可连上热点，配网网页会自动弹出；没有弹出时，用浏览器打开 192.168.4.1\n" \
      "· 在网页中选择家里的 Wi-Fi，输入密码后点“连接”；只支持 2.4G，不支持 5G\n"            \
      "· 成功后自动保存并返回，最多保存 3 个 Wi-Fi，优先连接最近用过的\n"                    \
      "· 要连 iPhone 热点时，请在个人热点中打开“最大兼容性”\n"                              \
      "· 在设置的“Wi-Fi 管理”中可删除已保存的网络\n"                                        \
      "\n【时间与时区】\n"                                                                \
      "· 联网后自动对时，之后每小时校准一次\n"                                              \
      "· +8 表示比世界标准时间快 8 小时；橙色表示正在实行夏令时\n"                           \
      "· 在设置中可更换两个城市\n"                                                         \
      "\n【节日】\n"                                                                      \
      "· 支持中国和爱尔兰的节日：红色为法定假日，橙色为其他节日\n"                          \
      "· 平时显示下一个节日还有几天，北京卡片同时显示农历\n"                                \
      "\n【整点报时】\n"                                                                  \
      "· 每到整点响两声；按时区 1 的时间，22:00 至次日 7:00 不响\n"                         \
      "· 在设置中开关，打开时会试响一次\n"                                                  \
      "\n【语言】\n"                                                                      \
      "· 在设置中选择“语言”，可切换中文或英文\n"                                            \
      "\n【设置】\n"                                                                      \
      "· 上/下选择，确定修改，长按确定保存并返回",                                          \
      "[Buttons]\n"                                                                       \
      "- OK: open this help\n"                                                            \
      "- Hold OK: settings\n"                                                             \
      "- Up/Down: screen brightness\n"                                                    \
      "\n[Wi-Fi setup]\n"                                                                 \
      "- Wi-Fi setup opens by itself on first start; later choose \"Wi-Fi setup\" in settings\n" \
      "- The clock opens the hotspot WorldClock (password 12345678) and shows a QR code\n" \
      "- Scan it with the phone camera to join; the setup page opens. If it does not, "   \
      "open 192.168.4.1 in a browser\n"                                                   \
      "- Pick your home Wi-Fi, enter the password and tap Connect. 2.4 GHz only, no 5 GHz\n" \
      "- On success it saves and goes back by itself. Up to 3 networks are kept; the "    \
      "last used one is tried first\n"                                                    \
      "- For an iPhone hotspot, turn on \"Maximize Compatibility\"\n"                     \
      "- Delete saved networks in \"Saved Wi-Fi\" in settings\n"                          \
      "\n[Time and time zones]\n"                                                         \
      "- Time syncs online and is corrected every hour\n"                                 \
      "- +8 means 8 hours ahead of UTC; orange means daylight saving time\n"              \
      "- Change both cities in settings\n"                                                \
      "\n[Holidays]\n"                                                                    \
      "- China and Ireland: red is a public holiday, orange is another special day\n"     \
      "- Otherwise the days until the next holiday are shown; the Beijing card also "     \
      "shows the lunar date\n"                                                            \
      "\n[Hourly chime]\n"                                                                \
      "- Two beeps on the hour; silent from 22:00 to 07:00 in time zone 1\n"              \
      "- Turn it on or off in settings; it beeps once when turned on\n"                   \
      "\n[Language]\n"                                                                    \
      "- Choose \"Language\" in settings to switch between Chinese and English\n"         \
      "\n[Settings]\n"                                                                    \
      "- Up/Down to select, OK to change, hold OK to save and go back")

typedef enum {
#define WC_I18N_ID(id, zh, en) id,
    WC_I18N_STRINGS(WC_I18N_ID)
#undef WC_I18N_ID
    S_COUNT,
} wc_str_t;

void wc_i18n_set(int lang);  // wc_lang_t; out-of-range values select Chinese
int wc_i18n_lang(void);
// Text in the current language.
const char *wc_tr(wc_str_t id);
// Text in a given language (for example the language names themselves).
const char *wc_tr_lang(wc_str_t id, int lang);
