# 当前状态与后续待办

更新时间：2026-12-29

## 1. 功能状态矩阵

| 模块 | 状态 | 备注 |
| --- | --- | --- |
| Linux `4.9.112-argon` 启动 | 已验证 | `#77` 稳定启动至用户态；`msm8952.c` 零警告，禁用空 `qcom,leds@a300`，键盘防抖已提升至 `35ms` / `20us` |
| Recovery (`mmcblk0p27`) | 已验证 | 原厂 3.10.49 内核，带 `/sbin/su` 与 ADB |
| 240×320 `gc9305` SPI 显示 | 已验证 | 画面正常；`argon_spi_kickoff` 已降为 `pr_debug`；开机 logo 后偶发花屏待收尾 |
| Adreno 304 GPU / EGL / Gralloc | 已验证 | 启用 `GL_RENDER_DIRECT_TO_FRAMEBUFFER_QCOM` 与 `debug.hwui.{use_buffer_age,use_partial_updates}=false`，消除局部黑屏与切屏黑闪 |
| Wi-Fi (`prima` `wlan.ko`) | 已验证联网 | 已正常连接 AP 并获取 IPv4/IPv6；`SupplicantStaIfaceHal` 部分私有命令返回 `FAILURE_UNKNOWN`（非致命） |
| Bluetooth (`bt_smd`) | 已集成 | 设备树 `bluetooth/bt_smd.c` 与 HIDL 1.0；功能机设置页内置实时扫描/配对/取消配对（无崩溃） |
| 电池 / 背光 / 手电筒 / 震动 / 按键 | 已验证 | `gpio-keys.kl` 已映射 `key 116 ENDCALL`（配合 `end_button_behavior=3`）；`matrix-keypad`/`gpio-keys` 防抖 `35ms`；`button-backlight`（`leds@c000`）因 SPMI 仲裁器拒绝 APPS 写入保持禁用 |
| 相机预览与实拍 | 已验证 | `#77` 保留 V4L2 `device_caps` 修复；新增 `KeypadCamera` 实拍 `1600×1200` JPEG 正常 |
| Modem PIL (`subsys2`) + `rmt_storage` | 已验证 | 开机自动拉起 `rmt_storage`、`modem=ONLINE`、`apr_audio_svc` `OPENED` |
| QDSP6v2 APRv3 / ASoC 声卡 | 已验证 | `msm8909-skub-snd-card`（`card 0`）、`audio_route` 0 报错 |
| 音频 HAL + 播放/录音 | 已验证 | `tinyplay` 440 Hz 出声；`tinycap` 采到真实信号（`rms=115.6`） |
| Venus 硬件视频解码 | 已验证 | 720p H.264 / VP8 均成功解码 **24/24 帧及 EOS** |
| KeyChain / 证书服务 | 已验证 | `com.android.keychain/.KeyChainService` 启动正常，`DevicePolicyManager` 零报错 |
| 功能机应用套件 (`android_dumb_apps`) | 已完全替代原生 UI | 全部 12 个模块固化入 `/system`，原生 `SystemUI`/`TrebuchetGo`/`Settings`/`Camera2`/`PackageInstaller` 已 **100% 移除**；内置 `NotoSansCJK-Regular.ttc` 中文字体、`FallbackHome`、OrangeOS 运行时权限弹窗、连点 7 次版本号解锁开发者选项 |
| Memtrack HAL (`memtrack.msm8909` + HIDL) | 已验证 | `dumpsys meminfo` 实时上报 `GL mtrack: 6,156K`、`EGL mtrack: 1,800K` |
| RIL / 蜂窝网络 | 未开始 | `init.qcom.rc` 当前设置 `ro.radio.noril yes` |

## 2. 最新验证记录（`#77` 内核 + `OrangeOS 0.1` 纯净无原生 UI 正式版，已刷入并校验）

- 已刷入并完成完整 SHA-256 回读校验（零 `/data/app/` 覆盖，全量固化）：
  - `boot.img`（`mmcblk0p26`，`9105408` B）：`451a6d253bcad291f271010f18a51fd00f684bf4dadf439f7784869982fb5547`
  - `system.raw.img`（`mmcblk0p29`，`838860800` B）：`a68efd5bfabca191e9e4cce3a32985e40f7949a9624af56e2d7152a3700be8b9`
- 本轮主要变更：
  - **彻底移除原生 AOSP 界面应用**：`argon_go.mk` 与 `build-argon-los15.sh` 在启用 `android_dumb_apps` 时移除原生 `Settings`、`Camera2`、`PackageInstaller`（以及此前的 `SystemUI`、`TrebuchetGo`），仅保留无界面系统服务/Provider；并新增 `NotoSansCJK-Regular.ttc`（18 MB）解决中日韩字体方块问题（整包体积仍从 `369.6 MB` 降至 `342.6 MB`）。
  - **`KeypadSettings` 日常使用与开发者选项**：
    - 新增 `directBootAware="true"` 的 `FallbackHome`（`priority="-1000"`），替代原生 `Settings/FallbackHome` 完成 Android 8.1 Direct Boot 阶段切换；
    - 新增**连点 7 次版本号解锁开发者选项**（倒计时 Toast、`DEVELOPMENT_SETTINGS_ENABLED` 持久化），内含总开关、`ADB 调试`、充电亮屏、3 项动画缩放、点按反馈、指针位置、不保留活动与内存信息；
    - 新增独立「电池」（电量/省电模式开关/健康/温度/电压）、「存储」（内部/SD 卡/快速进入文件管理）、「连接」飞行模式+蓝牙重命名+独立蓝牙图标、「显示」字体大小调节、「声音」通话音量与铃声/通知/闹钟选择器（带试听）；
    - `AppDetailsActivity` 新增清除缓存、清除数据与精简中英权限名，并注册全部标准 `android.settings.*` Intent。
  - **`KeypadInstaller` 运行时权限控制器**：新增 `GrantPermissionsActivity` 接管 `REQUEST_PERMISSIONS`，恢复 `ACTION_INSTALL_PACKAGE` 全 scheme（`file://` + `content://`），成为系统唯一的特权安装器与权限控制器。
  - **`KeypadCamera` / `KeypadFiles` / `KeypadClock` / `KeypadSystemUI` / `KeypadLauncher` / `KeypadPhone` / `KeypadContacts` / `KeypadMessages` / `KeypadCalendar` / `KeypadCalculator`**：相机异步启动 + 数码变焦 + 全相册左右翻看；文件复制/移动/粘贴 + SD 卡切换 + 多图浏览；时钟自定义倒计时 + `HH:MM:SS`；`SystemUI` 新增浮于状态栏之上的快捷控制弹窗（Wi-Fi/蓝牙/手电筒/静音/设置/清通知）；`Launcher` 待机支持手电筒与长按 `#` 切换静音；`Phone` 新增通话记录 + 存号/发短信；`Contacts` 列表快捷拨号/短信/编辑与 `#` 搜索；`Messages` 联系人匹配 + 时间戳 + 删除；`Calendar` 新建日程/跳日期/`*`/`#`/`0` 快捷键；`Calculator` 百分比与 10 条历史记录；`init.qcom.rc` 开放 `/sys/class/leds/flashlight/brightness` `0666` 权限开机自生效。
- 实机验证结果：
  - `sys.boot_completed=1`，`/data/app/` 为空（12 个应用全部直接从 `/system` 加载），`/sys/class/leds/flashlight/brightness` 开机即为 `-rw-rw-rw-`；
  - `pm list packages` 确认 `com.android.settings` / `com.android.packageinstaller` / `com.android.camera2` / `trebuchet` 均为 **0 命中**，`logcat -b crash` 为空；
  - `cmd package resolve-activity` 确认 `android.settings.SETTINGS` → `KeypadSettings`、`REQUEST_PERMISSIONS` → `KeypadInstaller/GrantPermissionsActivity`、`INSTALL_PACKAGE (file://)` → `KeypadInstaller/MainActivity`、`MANAGE_APP_PERMISSIONS` → `KeypadSettings/AppDetailsActivity`；
  - 实机端到端验证：撤销 `KeypadCamera` 相机权限后启动自动弹出 OrangeOS 权限请求页并成功授权；`About` 中连点 7 次版本号解锁 `development_settings_enabled=1`；`Language` 页中日韩清晰无方块；`SystemUI` 快捷控制与真机后置 LED 手电筒实测开关正常（`1 -> 0`）；全套日常应用全部截图确认渲染正常。

## 3. 已知问题与后续待办

1. **已知小问题**：
   - 按键背光 `qcom,leds@c000` 在 Linux 4.9 下受限于 SPMI 仲裁器拒绝 APPS 写入，仍保持禁用。
2. **硬件收尾**：
   - 验证 Android 系统提示音/媒体播放与耳机/听筒路由（`EAR_S`、`HPHL`/`HPHR`）；
   - 按需排查 `SupplicantStaIfaceHal` 私有命令返回 `FAILURE_UNKNOWN`、`Power` HAL 缺失告警、`LightsService: Light 2` 告警；
   - 排查开机 logo 后偶发花屏；
   - 按需评估是否接入 `qmuxd` + `rild`（蜂窝网络）。
3. **功能机体验后续优化**：
   - 完善通讯录中文多击/拼音输入、锁屏凭据/SIM 锁回归；
   - 实机长按/连击验证 `35ms` 键盘防抖与 `ENDCALL` 挂机键手感。
