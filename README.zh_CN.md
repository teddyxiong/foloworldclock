<p align="right">
  <strong>简体中文</strong> · <a href="README.md">English</a>
</p>

# 世界时钟（FoloToy AI Passport 玩法）

世界时钟把 AI Passport 变成一台双城电子时钟：每张卡片用数码管显示当地时间，
附带日期、星期和下一个节日，北京卡片还显示农历。联网自动对时，整点报时，
界面支持中文和英文。

| 时钟 | 设置 | 热点配网 | 功能说明 |
| --- | --- | --- | --- |
| ![时钟](assets/images/world-clock/clock-zh.png) | ![设置](assets/images/world-clock/settings-zh.png) | ![热点配网](assets/images/world-clock/setup-zh.png) | ![功能说明](assets/images/world-clock/help-zh.png) |

以上均为从设备截取的真实画面。

## 功能

- 两个时区，可从 19 个城市中选择（北京、爱尔兰、伦敦、巴黎、柏林、莫斯科、迪拜、新德里、
  新加坡、香港、东京、首尔、悉尼、奥克兰、纽约、芝加哥、洛杉矶、圣保罗、UTC）。自动处理夏令时，
  夏令时期间时区数字显示为橙色。
- 中国节日（含农历节日和节气）与爱尔兰节日（公众假期、复活节、圣帕特里克节等）：当天是节日时
  显示节日名（法定假日红色、其他橙色），否则显示下一个节日的倒计时。
- 联网自动对时，每小时重新校准。
- 整点报时：每到整点响两声；按时区 1 的时间，22:00 至次日 7:00 不响。
- 不用装 App 的热点配网：设备开热点 `WorldClock`（密码 `12345678`）并显示二维码，手机扫码后
  在自动弹出的网页里选择 Wi-Fi 即可。最多保存 3 个网络，优先连接最近用过的。
- 中文 / 英文界面，可在设置中切换。

## 按键

| 按键 | 时钟页 | 设置页 |
| --- | --- | --- |
| 上 / 下 | 调节亮度 | 选择 / 修改 |
| 确定 | 打开功能说明 | 修改当前项 |
| 长按确定 | 进入设置 | 保存并返回 |

## 编译与烧录

需要 ESP-IDF 5.5.3（见[环境搭建](docs/development/engineering/environment-setup.zh_CN.md)）。

```bash
./tools/validate.sh                              # 主机测试 + 固件编译（默认中文）
WC_DEFAULT_LANG=en ./tools/validate.sh --firmware # 默认英文的固件
```

从地址 `0x0` 烧录 `build/FoloToy-AI-Passport-full.bin`，例如使用
[网页烧录工具](https://ai-passport.folotoy.cn/tools/web-flasher/)。整片烧录会清空已保存的设置和 Wi-Fi。

开发者可以把 `main/wc_wifi_local.example.h` 复制为 `main/wc_wifi_local.h`（已被 Git 忽略），
编进一个备用网络。用它编译的固件不要对外发布。

## 目录结构

| 路径 | 内容 |
| --- | --- |
| `main/wc_ui.c` | 时钟、设置、Wi-Fi 管理、配网与功能说明页面 |
| `main/wc_time.c`、`main/wc_holiday.c` | 时区、夏令时、节日、农历 |
| `main/wc_net.c`、`main/portal.html` | Wi-Fi、对时、热点配网网页 |
| `main/wc_i18n.h` | 全部界面文字（中英文） |
| `tests/test_world_clock.c` | 主机测试（时区、历法、设置、配网工具函数） |

本项目基于 [FoloToy/ai-passport](https://github.com/FoloToy/ai-passport)（MIT 许可）。字体
Noto Sans SC 与 DSEG7 均采用 SIL Open Font License，详见 [assets/README.zh_CN.md](assets/README.zh_CN.md)。
