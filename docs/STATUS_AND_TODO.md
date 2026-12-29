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

- 已刷入并完成完整 SHA-256 回读校验：
  - `boot.img`（`mmcblk0p26`，`9105408` B）：`6a60ecf5f02a9e1ce2821156ee0975f67a5a11fd92925b1c9b897376cda45c3b`
  - `system.raw.img`（`mmcblk0p29`，`838860800` B）：`e717ae0447876b47385874da96fbcc9eb1d9838cba111bd574a3ed4201678d9f`
- 本轮主要变更：
  - **彻底移除原生 AOSP 界面应用**：`argon_go.mk` 与 `build-argon-los15.sh` 在启用 `android_dumb_apps` 时移除原生 `Settings`、`Camera2`、`PackageInstaller`（以及此前的 `SystemUI`、`TrebuchetGo`），仅保留无界面系统服务/Provider；并新增 `NotoSansCJK-Regular.ttc`（18 MB）解决中日韩字体方块问题（整包体积仍从 `369.6 MB` 降至 `342.6 MB`）。
  - **`KeypadSettings` 日常使用与开发者选项**：
    - 新增 `directBootAware="true"` 的 `FallbackHome`（`priority="-1000"`），替代原生 `Settings/FallbackHome` 完成 Android 8.1 Direct Boot 阶段切换；
    - 新增**连点 7 次版本号解锁开发者选项**（倒计时 Toast、`DEVELOPMENT_SETTINGS_ENABLED` 持久化），内含总开关、`ADB 调试`、充电亮屏、3 项动画缩放、点按反馈、指针位置、不保留活动与内存信息；
    - 新增独立「电池」（电量/省电模式开关/健康/温度/电压）、「存储」（内部/SD 卡/快速进入文件管理）、「连接」飞行模式+蓝牙重命名+独立蓝牙图标、「显示」字体大小调节、「声音」通话音量与铃声/通知/闹钟选择器（带试听）；
    - `AppDetailsActivity` 新增清除缓存、清除数据与精简中英权限名，并注册全部标准 `android.settings.*` Intent。
  - **`KeypadInstaller` 运行时权限控制器**：新增 `GrantPermissionsActivity` 接管 `REQUEST_PERMISSIONS`，恢复 `ACTION_INSTALL_PACKAGE` 全 scheme（`file://` + `content://`），成为系统唯一的特权安装器与权限控制器。
  - **`KeypadCamera` / `KeypadFiles` / `KeypadClock`**：相机改为异步打开 + 全相册左右翻看 + 上下数码变焦；文件管理新增复制/移动/粘贴、SD 卡切换与图片左右翻看；时钟新增自定义倒计时分钟数与 `HH:MM:SS` 格式。
- 实机验证结果：
  - `sys.boot_completed=1`，`pm list packages` 确认 `com.android.settings` / `com.android.packageinstaller` / `com.android.camera2` / `trebuchet` 均为 **0 命中**，`logcat -b crash` 为空；
  - `cmd package resolve-activity` 确认 `android.settings.SETTINGS` → `KeypadSettings`、`REQUEST_PERMISSIONS` → `KeypadInstaller/GrantPermissionsActivity`、`INSTALL_PACKAGE (file://)` → `KeypadInstaller/MainActivity`、`MANAGE_APP_PERMISSIONS` → `KeypadSettings/AppDetailsActivity`；
  - 实机端到端验证：撤销 `KeypadCamera` 相机权限后启动自动弹出 OrangeOS 权限请求页，按确认键成功授权（`CAMERA: granted=true`）；`About` 中连点 7 次版本号显示倒计时并解锁 `development_settings_enabled=1`；`Language` 页 `中文 (中国)`、`中文 (台灣)`、`日本語`、`한국어` 全部清晰无方块；`Battery`、`Storage`、`Connections`、`Sound`、`AppDetails`、`Permissions` 全部截图确认渲染正常。

## 3. 已知问题与后续待办

1. **已知小问题**：
   - 按键背光 `qcom,leds@c000` 在 Linux 4.9 下受限于 SPMI 仲裁器拒绝 APPS 写入，仍保持禁用。
   - 最新日常应用打磨（`SystemUI` 快捷控制与真机手电筒、`Launcher` 手电筒/长按 `#` 静音、`Phone` 通话记录与存号发短信、`Contacts` 快捷操作、`Messages` 联系人匹配与删除、`Calendar` 新建日程与跳日期、`Calculator` 百分比与历史记录）及 `init.qcom.rc` 手电筒 `0666` 权限均已热装实机验证，下次整包构建 `boot.img` + `system.img` 时自动固化。
2. **硬件收尾**：
   - 验证 Android 系统提示音/媒体播放与耳机/听筒路由（`EAR_S`、`HPHL`/`HPHR`）；
   - 按需排查 `SupplicantStaIfaceHal` 私有命令返回 `FAILURE_UNKNOWN`、`Power` HAL 缺失告警、`LightsService: Light 2` 告警；
   - 排查开机 logo 后偶发花屏；
   - 按需评估是否接入 `qmuxd` + `rild`（蜂窝网络）。
3. **功能机体验后续优化**：
   - 完善通讯录中文多击/拼音输入、锁屏凭据/SIM 锁回归；
   - 实机长按/连击验证 `35ms` 键盘防抖与 `ENDCALL` 挂机键手感。
