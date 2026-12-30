# 当前状态与后续待办

更新时间：2026-12-30

## 1. 功能状态矩阵

| 模块 | 状态 | 备注 |
| --- | --- | --- |
| Linux `4.9.112-argon` 启动与休眠 | 已验证 | `#83` 稳定启动；开机后切 `schedutil`（`800–1094 MHz`）、`lpm_levels_legacy` 已启用、`argon-battery` 提供 `usb` psy + `extcon0` 联动 USB 拔线 LPM、`prima` 默认开启 WoWLAN `any`，`pm_test=core` 全链路（含 CPU1 热插拔与 `syscore`）零失败 |
| Recovery (`mmcblk0p27`) | 已升级至 4.9 已验证 | **OrangeOS Recovery**（LineageOS 15.1 + Linux `4.9.112-argon #77`），原生 `uid=0(root)` ConfigFS ADB（无需 `/sbin/su`）、RGB565 `240×320` 橙色列表界面与实时电量、物理方向键/`OK` 适配、`panic=5`；旧版 3.10.49 Recovery 已完整备份于 `backups/working-recovery/` |
| 240×320 `gc9305` SPI 显示 | 已验证 | 画面正常；`argon_spi_kickoff` 已降为 `pr_debug`；开机 logo 后偶发花屏待收尾 |
| Adreno 304 GPU / EGL / Gralloc | 已验证 | 启用 `GL_RENDER_DIRECT_TO_FRAMEBUFFER_QCOM` 与 `debug.hwui.{use_buffer_age,use_partial_updates}=false`，消除局部黑屏与切屏黑闪 |
| Wi-Fi (`prima` `wlan.ko`) | 已验证联网 | 已正常连接 AP 并获取 IPv4/IPv6；`SupplicantStaIfaceHal` 部分私有命令返回 `FAILURE_UNKNOWN`（非致命） |
| Bluetooth (`bt_smd`) | 已集成 | 设备树 `bluetooth/bt_smd.c` 与 HIDL 1.0；功能机设置页内置实时扫描/配对/取消配对（无崩溃） |
| 电池 / 背光 / 手电筒 / 震动 / 按键 | 已验证 | `gpio-keys.kl` 已映射 `key 116 ENDCALL`（应用内透传+`BACK` 回退+1.2s 长按回桌面）；`matrix-keypad`/`gpio-keys` 防抖 `35ms`；**`button-backlight`（`qcom,leds@c000` / PM8909 GPIO 1）已在 `#79` 修复并验证**（修复 `spmi-pmic-arb` v2 误用 IRQ owner 表拦截写操作，亮屏按键点亮、5s 无操作自动熄灭） |
| 相机预览与实拍 | 已验证 | `#77` 保留 V4L2 `device_caps` 修复；新增 `KeypadCamera` 实拍 `1600×1200` JPEG 正常 |
| Modem PIL (`subsys2`) + `rmt_storage` | 已验证 | 开机自动拉起 `rmt_storage`、`modem=ONLINE`、`apr_audio_svc` `OPENED` |
| QDSP6v2 APRv3 / ASoC 声卡 | 已验证 | `msm8909-skub-snd-card`（`card 0`）、`audio_route` 0 报错 |
| 音频 HAL + 播放/录音 | 已验证 | `tinyplay` 440 Hz 出声；`tinycap` 采到真实信号（`rms=115.6`） |
| Venus 硬件视频解码 | 已验证 | 720p H.264 / VP8 均成功解码 **24/24 帧及 EOS** |
| KeyChain / 证书服务 | 已验证 | `com.android.keychain/.KeyChainService` 启动正常，`DevicePolicyManager` 零报错 |
| 功能机应用套件 (`android_dumb_apps`) | 已完全替代原生 UI | 全部 14 个模块（`cc.jaxy.oos.*` + `com.android.systemui`）固化入 `/system`，原生 `SystemUI`/`TrebuchetGo`/`Settings`/`Camera2`/`PackageInstaller` 已 **100% 移除**；内置 `NotoSansCJK-Regular.ttc`、`NotoColorEmoji.ttf`、**Chromium WebView `138.0.7204.63`**（单进程）、双模式浏览器 `KeypadBrowser`、多语言 T9/拼音输入法 `KeypadIME`、`default-permissions-oos.xml` 全量预授权 |
| Memtrack HAL (`memtrack.msm8909` + HIDL) | 已验证 | `dumpsys meminfo` 实时上报 `GL mtrack: 6,156K`、`EGL mtrack: 1,800K` |
| RIL / 蜂窝网络 | 未开始 | `init.qcom.rc` 当前设置 `ro.radio.noril yes` |

## 2. 最新验证记录（`#77` 内核 + `OrangeOS 0.1` 纯净正式版 + 多语言 T9 输入法，已刷入并校验）

- 已刷入并完成完整 SHA-256 回读校验（零 `/data/app/` 覆盖，全量固化）：
  - `boot.img`（`mmcblk0p26`，`9105408` B）：`451a6d253bcad291f271010f18a51fd00f684bf4dadf439f7784869982fb5547`
  - `recovery.img`（`mmcblk0p27`，`13850624` B）：`fa7811a9756bf90d17d0fc84eadc31541f3728bcfa13d1499792c44f5ce008bb`
  - `system.raw.img`（`mmcblk0p29`，`838860800` B）：`1a68ecd0912556754e53cf3f76b8baf5d9e7c7a260df31e929169c016f32d922`
- **新增 Chromium WebView `138.0.7204.63` + OrangeOS 双模式浏览器（`cc.jaxy.oos.browser`）**：
  - 集成 LineageOS 官方最新支持 Android 8.1 的 ARMv7 **Chromium WebView `138.0.7204.63`**（Android Go 单进程模式 `Multiprocess enabled: false`），配合 `public.libraries.txt` 加入 `libwebviewchromium_plat_support.so` 与 `patches/los15.1/external_chromium_webview_extract_jni.patch` 提取 `/system/app/webview/lib/arm/libwebviewchromium.so`；
  - 新增 `KeypadBrowser`（`99 KB` APK）：零内存主页 + 虚拟鼠标指针/滚屏双模式（`*` 切换、`OK` 模拟点击并自动触发 `KeypadIME` 网页输入、`2/8` 翻页、`1/3` 缩放、`0` 地址栏、内置域名广告拦截与无图省流）+ 一键（`5`）极速纯文本阅读模式；
  - 实机真网压测（`m.baidu.com`）：Adreno 304 硬件加速渲染与滚屏流畅，浏览器总内存仅 **`83.0 MB` PSS（Private Dirty `41.5 MB`）**，系统仍余 **`154.9 MB` `MemAvailable` + `235 MB` 空闲 zram**，零崩溃、`/data/app/` 为空；
  - **挂机键（`ENDCALL`）编辑态删字适配**：新增 `patches/los15.1/frameworks_base_endcall_ime.patch`（配合 `KeypadIME`），还原 Nokia 8110 4G 原机红键语义——通话时挂断、输入法激活时透传为退格/连删（C 键）及关闭面板、非编辑态返回桌面/休眠；同时将浏览器虚拟指针升级为深色实心箭头（白外晕+橙细边），深浅底色网页均清晰。
- **新增 Linux `4.9.112-argon` OrangeOS Recovery（`mmcblk0p27`）**：
  - 彻底告别旧版 3.10.49 内核与 `/sbin/su` 注入方案，直接基于 `los15.1/bootable/recovery` + Linux `4.9.112-argon #77` 构建（`patches/los15.1/bootable_recovery_argon.patch`、`device/nokia/argon/recovery/root/`、`device/nokia/argon/rootdir/recovery.fstab`）；
  - `minui/graphics_fbdev` 新增 16-bit RGB565 离屏转换 + `FBIOPAN_DISPLAY`，匹配 `gc9305` SPI 屏零溢出；
  - 深度适配 `240×320` 橙色主题列表界面（`8×14` 字体、`52×52` OrangeOS 橙片图标、实时电量显示、物理 `UP/DOWN/LEFT/RIGHT/OK/BACK` 导航）；
  - `/init.recovery.qcom.rc` 实现 Linux 4.9 ConfigFS USB Gadget + 原生 root `adbd`（支持 `adb sideload`），`IsUsbConnected()` 适配 `/sys/class/udc/msm_hsusb/state`，背光控制与 `panic=5` 均已就绪；
  - 实机 17 秒冷启动入 Recovery、`uid=0(root)`、`/system`/`/cache`/`/data` 挂载与帧缓冲截屏均验证通过，且已正常重启回 OrangeOS 主系统。
- 本轮主要变更（多语言 T9 输入法 + 系统 UI 深度适配）：
  - **新增 `:ime` / `KeypadIME`（`cc.jaxy.oos.ime`）**：零 SQLite、自研 `O(log N)` 二进制词典引擎（`ime/scripts/build_dicts.py` 生成，总 APK 仅 `1.1 MB`，实机常驻内存约 `14.2 MB` PSS）：
    - 内置 **7 种语言离线词典**：简体中文拼音（`zh.t9p`，412 音节 + 24,000 现代词组 + T9 简拼，源自 `rime-ice`）、英/法/德/西/俄 5 种 T9 词典（各 12k–15k 词，源自 AOSP LatinIME）、日语假名→汉字词典（`ja.t9j`，5k 词，源自 ICU EDICT），外加 `abc` 多击与 `123` 数字模式及 500 条本地 LRU 词频学习；
    - 深度适配物理按键：`#` 短按切换已启用语言/长按弹出快速模式选择，`1` 智能标点循环，`*` 弹出 3×3 标点/符号/全彩 Emoji 面板（`1–9` 快选、`0` 翻页、`*` 切标签、常用 Emoji 置顶，72 个 Emoji 全部经 Android 8.1 `NotoColorEmoji.ttf` 校验零方块），`BACK` 智能删字/清组合，焦点离开文本框自动隐藏；
  - **SystemUI & Settings & Common 联动**：`KeypadSystemUI` 状态栏新增实时橙色输入法模式胶囊（由 `cc.jaxy.oos.action.IME_STATE` 广播驱动）；`KeypadSettings` 将「语言」升级为「语言与输入法」，内置「T9 键盘」独立配置页（启用状态、7 语言独立 Switch、句首自动大写、词频学习、按键震动，并接管 `INPUT_METHOD_SETTINGS`）；`KeypadEditText` 在 `KeypadIME` 激活时自动让渡按键控制并保留原生多击回退；
  - **内置彩色 Emoji 字体**：`argon_go.mk` 加入 `NotoColorEmoji.ttf`（`7.0 MB`），全系统输入框、短信、联系人及选词面板均可原生渲染彩色 Emoji。
  - **此前已固化能力**：彻底移除原生 `SystemUI`/`TrebuchetGo`/`Settings`/`Camera2`/`PackageInstaller`（13 个自研模块全部固化入 `/system`），内置 `NotoSansCJK-Regular.ttc`、`FallbackHome`、连点 7 次版本号解锁开发者选项、`KeypadInstaller` 接管运行时权限弹窗与全套日常应用打磨。
- 实机验证结果：
  - `sys.boot_completed=1`，`/data/app/` 为空（13 个应用全部直接从 `/system` 加载），`ime list -s` 默认启用 `cc.jaxy.oos.ime/.KeypadImeService`，`logcat -b crash` 为空；
  - 实机端到端截图验证：`Settings → T9 keyboard` 开关页正常；中文全拼 `64426` → `你好` 候选与音节胶囊正常且中键上屏后焦点留在当前框；`#` 切换 `en` 同步更新状态栏与底栏徽章；`43556` 联想 `hello` + `1` 智能标点 `.` 正常；`*` 3×3 符号/全彩 Emoji 面板零方块且成功插入 `你好hello.😀`；切焦至非编辑按钮后输入法栏与状态栏徽章自动隐藏。

## 3. 已知问题与后续待办

1. **最新内核与全链路性能优化验证（`#85`）**：
   - `boot.img`（`mmcblk0p26`，`9076736` B）：`9932d0cd909ec4f0fb92459a08f0f0726c0eba6251f95c6ddcff4a18f5ce76e3`（含 `#82/#83` 深度休眠、`#84` GC9305 唤醒防花屏与背光渐亮修复、`matrix-keypad` 深睡唤醒源，以及 `#85` 全链路性能与内存优化）；
   - **实测性能与内存收益**：`mdp3_ctrl_pan_display` 首帧释放永久泄漏的 `12 MiB` `cont_splash` 物理内存（`MemTotal` `389.8 MB → 402.1 MB`）；关闭 `DEBUG_PREEMPT`/`SCHED_DEBUG`/`SLUB_DEBUG` 热路径调试开销（内核 `Slab` `47.4 MB → 39.0 MB`，开机 `Free RAM` `113.6 MB → 150.9 MB`）；ZRAM 切换为 `lz4`；eMMC 切 `deadline` + `read_ahead_kb=128` + `iostats=0`；`schedutil` 调优（`500/20000us` + `hispeed 1094MHz@85%`）；Android Go Dalvik/dex2oat 堆收敛（`64m/128m`、`dex2oat-Xmx=128m`、`threads=2`）；`WCNSS_qcom_cfg.ini` 关闭 `wlanLoggingEnable=0` 消除每秒 3.5 次 Netlink 报错唤醒；`ArgonFramebuffer` / `HWComposer` 接入息屏 `FBIOBLANK` 将息屏 `TE_GPIO` 中断从 62 Hz 降至 `0` 并采用 ARM NEON 向量化每帧 RGBA8888 → RGB565 转换、`mdss_spi_panel_kickoff` 改为单次整帧 `memcpy`。
   - **亮屏/熄屏/滑盖/锁屏统一生命周期**（`services.jar` + `KeypadSystemUI.apk`）：滑盖/翻盖无安全密码时键盘锁严格由物理盖子控制，开盖/直板机熄屏任意物理键可唤醒并自动消费该唤醒按键，合盖防误触。
2. **硬件收尾**：
   - 验证 Android 系统提示音/媒体播放与耳机/听筒路由（`EAR_S`、`HPHL`/`HPHR`）；
   - 按需排查 `SupplicantStaIfaceHal` 私有命令返回 `FAILURE_UNKNOWN`、`Power` HAL 缺失告警；
   - 排查开机 logo 后偶发花屏；
   - 按需评估是否接入 `qmuxd` + `rild`（蜂窝网络）。
3. **功能机体验后续优化**：
   - 锁屏凭据/SIM 锁回归与多语言输入法长句连续联想优化；
   - 实机长按/连击验证 `35ms` 键盘防抖与 `ENDCALL` 挂机键手感。
