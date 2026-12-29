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
| 功能机应用套件 (`android_dumb_apps`) | 已验证正式版 | 全部 12 个模块固化入 `/system`；`KeypadSettings`、`KeypadInstaller`、`KeypadSystemUI` 为 `platform` 签名特权应用；`Settings` **零 AOSP 原生跳转**，含独立 `AppDetailsActivity` 与实时权限开关 |
| Memtrack HAL (`memtrack.msm8909` + HIDL) | 已验证 | `dumpsys meminfo` 实时上报 `GL mtrack: 6,156K`、`EGL mtrack: 1,800K` |
| RIL / 蜂窝网络 | 未开始 | `init.qcom.rc` 当前设置 `ro.radio.noril yes` |

## 2. 最新验证记录（`#77` 内核 + `OrangeOS 0.1` 全特权正式版，已刷入并校验）

- 已刷入并完成完整 SHA-256 回读校验：
  - `boot.img`（`mmcblk0p26`，`9105408` B）：`6a60ecf5f02a9e1ce2821156ee0975f67a5a11fd92925b1c9b897376cda45c3b`
  - `system.raw.img`（`mmcblk0p29`，`838860800` B）：`15cecb4174514b2c5286282eddaba57f95da26bb001a0ad90caf20caae030978`
- 本轮主要变更：
  - `scripts/build-argon-los15.sh`：自动同步 `device/nokia/argon/keylayout/{gpio-keys,matrix_keypad,qpnp_pon}.kl` 与 `overlay/.../dimens.xml`（`28dp`），并清理旧版 `system/app/KeypadSettings` 避免与 `system/priv-app/KeypadSettings` 并存。
  - `device/nokia/argon/keylayout/gpio-keys.kl`：`key 116 POWER` → `key 116 ENDCALL`，并配合 `settings put system end_button_behavior 3`（`HOME | SLEEP`）对齐塞班/KaiOS 挂机键语义。
  - `kernel-4.9` / `patches/kernel-4.9/files/arch/arm64/boot/dts/qcom/msm8905-nokia-argon.dts`：提升 `matrix-keypad`（`debounce-delay-ms=35`、`col-scan-delay-us=20`）与 `gpio-keys`（`volume_up`/`end_key` `debounce-interval=35`）防抖参数。
  - `android_dumb_apps`：
    - 新增独立 `AppDetailsActivity`（`org.argon.keypad.action.APP_DETAILS`，Launcher 与 Settings 共用），支持 `Open`、`Force stop`、`Uninstall`、`Permissions` 实时 Switch 开关与包信息展示。
    - `Settings` 全面移除 `Settings.ACTION_*` 跳转，内置 Wi-Fi 隐藏网络、蓝牙实时扫描配对、移动网络信息、日期时间/时区/手动设时、语言切换、`ADB debugging` 开关。
    - `KeypadSettings` 升级为 `platform` 签名特权模块（`system/priv-app/KeypadSettings`）。
    - **关键启动修复**：`KeypadInstaller` 固化进 `system/priv-app/` 后，最初因同时匹配 `ACTION_INSTALL_PACKAGE` + `file://` 与 `com.android.packageinstaller` 冲突导致 `PackageManagerService.getRequiredInstallerLPr()` 抛出 `There must be exactly one installer`。修复为 `ACTION_INSTALL_PACKAGE` 仅声明 `content://` scheme（保留 `ACTION_VIEW` 支持 `file://`/`content://` 与 `ACTION_DELETE`/`UNINSTALL_PACKAGE` `priority="100"`），同时保留 `com.android.packageinstaller` 以支持运行时权限弹窗。
- 实机验证结果：
  - `sys.boot_completed=1`，内核 `4.9.112-argon #77`，`logcat -b crash` **为空**；
  - `/system/priv-app/{KeypadSettings,KeypadInstaller,KeypadSystemUI}` 与 `/system/app/{KeypadFiles,KeypadCamera,...}` 路径正确，已清除 `/data/app/` 旧覆盖包；
  - `KeypadSettings` 的 7 项特权权限（`WRITE_SECURE_SETTINGS`、`SET_TIME_ZONE`、`SET_TIME`、`CHANGE_CONFIGURATION`、`FORCE_STOP_PACKAGES`、`GRANT_RUNTIME_PERMISSIONS`、`REVOKE_RUNTIME_PERMISSIONS`）**全部 `granted=true`**；
  - `dumpsys input` 确认 `Device 5: gpio-keys` 已加载 `/system/usr/keylayout/gpio-keys.kl`，`end_button_behavior=3`；
  - `StatusBar` 实测 `240×21`（`28dp`）；
  - `cmd package resolve-activity` 确认 `APP_DETAILS` → `org.argon.keypad.settings.AppDetailsActivity`，`INSTALL_PACKAGE (content://)` → `org.argon.keypad.installer.MainActivity`，`DELETE` → `org.argon.keypad.installer.MainActivity`；
  - 实机截图确认 `App details`、`Permissions`（实时 Switch）、`Settings`、`Date and time`、`Language`、`Security`、`Bluetooth devices`（自动触发系统位置权限弹窗且无崩溃）、待机 `Options` 全部渲染清晰正常。

## 3. 已知问题与后续待办

1. **已知小问题**：
   - `core_tiny.mk` 未内置 CJK 字体，`Language` 页面中 `zh-CN` / `zh-TW` / `ja-JP` 原生名称显示为方块（`□□`）；可后续精简内置 CJK 字体或在无 CJK 字体时回退英文显示。
   - 按键背光 `qcom,leds@c000` 在 Linux 4.9 下受限于 SPMI 仲裁器拒绝 APPS 写入，仍保持禁用。
   - `ACTION_VIEW`（`application/vnd.android.package-archive`）在系统默认 chooser 中仍会与 `com.android.packageinstaller` 并列，而 `Files` 等调用 `ACTION_INSTALL_PACKAGE` (`content://`) 会直接进入 `KeypadInstaller`。
   - `KeypadCamera` 可优化为后台线程打开相机并显示 `Opening…` 提示。
2. **硬件收尾**：
   - 验证 Android 系统提示音/媒体播放与耳机/听筒路由（`EAR_S`、`HPHL`/`HPHR`）；
   - 按需排查 `SupplicantStaIfaceHal` 私有命令返回 `FAILURE_UNKNOWN`、`Power` HAL 缺失告警、`LightsService: Light 2` 告警；
   - 排查开机 logo 后偶发花屏；
   - 按需评估是否接入 `qmuxd` + `rild`（蜂窝网络）。
3. **功能机体验后续优化**：
   - 完善通讯录中文多击/拼音输入、锁屏凭据/SIM 锁回归；
   - 实机长按/连击验证 `35ms` 键盘防抖与 `ENDCALL` 挂机键手感。
