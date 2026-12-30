<p align="right">
  <a href="README.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# World Clock for FoloToy AI Passport

World Clock turns AI Passport into a two-city digital clock. Each card shows the
local time on seven-segment digits, the date and weekday, and the next holiday;
the Beijing card also shows the Chinese lunar date. It sets its time over Wi-Fi,
beeps on the hour, and its interface switches between Chinese and English.

| Clock | Settings | Wi-Fi setup | Help |
| --- | --- | --- | --- |
| ![Clock](assets/images/world-clock/clock-en.png) | ![Settings](assets/images/world-clock/settings-en.png) | ![Wi-Fi setup](assets/images/world-clock/setup-en.png) | ![Help](assets/images/world-clock/help-en.png) |

The images are screenshots captured from the device.

## Features

- Two time zones from 19 cities (Beijing, Ireland, London, Paris, Berlin, Moscow, Dubai,
  Delhi, Singapore, Hong Kong, Tokyo, Seoul, Sydney, Auckland, New York, Chicago,
  Los Angeles, Sao Paulo, UTC). Daylight saving time is applied automatically; the UTC
  offset turns orange while it is active.
- Holidays for China (including lunar festivals and solar terms) and Ireland (bank
  holidays, Easter, St Patrick's Day and more): today's holiday in red (public holiday)
  or orange, otherwise a countdown to the next one.
- Time from the internet, re-synchronised every hour.
- Hourly chime: two beeps on the hour, silent from 22:00 to 07:00 in time zone 1.
- Wi-Fi setup without an app: the clock opens the hotspot `WorldClock` (password
  `12345678`) and shows a QR code; scan it, pick your Wi-Fi on the page that opens, done.
  Up to three networks are kept and the last used one is tried first.
- Chinese and English interface, switchable in settings.

## Controls

| Key | Clock page | Settings |
| --- | --- | --- |
| Up / Down | Screen brightness | Select / change |
| OK | Help page | Change the selected item |
| Hold OK | Settings | Save and go back |

## Build and flash

Requires ESP-IDF 5.5.3 (see [environment setup](docs/development/engineering/environment-setup.md)).

```bash
./tools/validate.sh                              # host tests + firmware build (Chinese by default)
WC_DEFAULT_LANG=en ./tools/validate.sh --firmware # English-default firmware
```

Flash `build/FoloToy-AI-Passport-full.bin` from address `0x0`, for example with the
[web flasher](https://ai-passport.folotoy.cn/tools/web-flasher/). A full flash resets
saved settings and Wi-Fi.

Developers can compile in a fallback network by copying
`main/wc_wifi_local.example.h` to `main/wc_wifi_local.h` (ignored by Git). Never
publish firmware built with it.

## Project layout

| Path | Contents |
| --- | --- |
| `main/wc_ui.c` | Clock, settings, Wi-Fi, setup and help pages |
| `main/wc_time.c`, `main/wc_holiday.c` | Time zones, daylight saving, holidays, lunar calendar |
| `main/wc_net.c`, `main/portal.html` | Wi-Fi, time sync, hotspot setup page |
| `main/wc_i18n.h` | All interface text in Chinese and English |
| `tests/test_world_clock.c` | Host tests (time zones, calendars, settings, setup helpers) |

This project is based on [FoloToy/ai-passport](https://github.com/FoloToy/ai-passport)
(MIT License). Fonts: Noto Sans SC and DSEG7, both under the SIL Open Font License; see
[assets/README.md](assets/README.md).
