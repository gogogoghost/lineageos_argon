# 当前状态与后续待办

更新时间：2026-12-29

## 1. 功能状态矩阵

| 模块 | 状态 | 备注 |
| --- | --- | --- |
| Linux `4.9.112-argon` 启动 | 已验证 | `#76` 稳定启动至用户态；`msm8952.c` 零警告，已禁用空的 `qcom,leds@a300` 消除 `-ECHILD` 报错 |
| Recovery (`mmcblk0p27`) | 已验证 | 原厂 3.10.49 内核，带 `/sbin/su` 与 ADB |
| 240×320 `gc9305` SPI 显示 | 已验证 | 画面正常；`argon_spi_kickoff` 已降为 `pr_debug`；开机 logo 后偶发花屏及切屏局部黑闪待收尾 |
| Adreno 304 GPU / EGL / Gralloc | 已验证窗口渲染 | 启用 `GL_RENDER_DIRECT_TO_FRAMEBUFFER_QCOM`，并新增 `debug.hwui.use_buffer_age=false`、`debug.hwui.use_partial_updates=false`，**彻底消除 `Phone` / `Settings` 局部黑屏与切屏黑闪** |
| Wi-Fi (`prima` `wlan.ko`) | 已验证联网 | 已正常连接 AP 并获取 IPv4/IPv6；`SupplicantStaIfaceHal` 部分私有命令（BT 共存/RxFilter/Suspend）返回 `FAILURE_UNKNOWN`（非致命） |
| Bluetooth (`bt_smd`) | 已集成 | 设备树 `bluetooth/bt_smd.c` 与 HIDL 1.0；功能机设置页已补充蓝牙开关 |
| 电池 / 背光 / 手电筒 / 震动 / 按键 | 已验证 | `argon-battery`、`lights.argon`、`leds-argon-torch`；`button-backlight`（`leds@c000`）因 SPMI 仲裁器拒绝 APPS 写入而保持禁用 |
| 相机预览 | 已验证 | `#76` 修复 `camera.c`/`msm.c` 的 V4L2 `device_caps`，`Camera2` 与 `ArgonCameraTest` 均无 `Bad caps` 警告；退出 `Camera2` 时原厂 `camera.msm8909.so` 会等待不存在的 `display.qservice` 约 5 秒 |
| Modem PIL (`subsys2`) + `rmt_storage` | 已验证 | 开机自动拉起 `rmt_storage`、设置 `subsys2/restart_level RELATED` 并触发 `boot_adsp`，`modem=ONLINE`、`apr_audio_svc` `OPENED` |
| QDSP6v2 APRv3 / ASoC 声卡 | 已验证 | 开机自动注册 `msm8909-skub-snd-card`（`card 0`）、`Headset Jack` / `Button Jack`；`audio_route` **0 报错** |
| 音频 HAL + 播放/录音 | 已验证 | 开机自动 `Loaded primary audio interface`；`tinyplay` 440 Hz 测试音已确认出声；`tinycap` 采到真实信号（`rms=115.6`） |
| Venus 硬件视频解码 | 已验证 | `ArgonCodecFrameCheck` 实测 `OMX.qcom.video.decoder.avc`（720p H.264）与 `OMX.qcom.video.decoder.vp8`（720p VP8）均成功解码 **24/24 帧及 EOS（24 个不同校验和）** |
| KeyChain / 证书服务 | 已验证 | 已加入 `argon_go.mk`，`com.android.keychain/.KeyChainService` 启动正常，`DevicePolicyManager` 零报错 |
| 功能机键盘应用套件 (`android_dumb_apps`) | 已验证 OrangeOS 正式版 | 已抽离至共享仓库 `~/project/android_dumb_apps`；OrangeOS 扁平深色主题 + 开机动画（`bootanimation.zip`，`154023` B）+ 全透明沉浸式状态栏（禁用 `defaultFocusHighlightEnabled` 消除 10% 白罩）+ 形态感知物理锁屏（`ro.keypad.form_factor=slider`，合盖休眠锁屏、滑开自动解锁）均已固化入 `system.img` 并实机验证 |
| Memtrack HAL (`memtrack.msm8909` + HIDL) | 已验证 | `android.hardware.memtrack@1.0-service`、`impl.so`、`memtrack.msm8909.so`（9 字符 KGSL flags）与 `manifest.xml` 注册均已生效；`Couldn't load memtrack module` 报错完全消除，`dumpsys meminfo` 实时上报 `GL mtrack: 6,156K`、`EGL mtrack: 1,800K` |
| RIL / 蜂窝网络 | 未开始 | `init.qcom.rc` 当前设置 `ro.radio.noril yes` |

## 2. 最新验证记录（`#76` 内核 + OrangeOS 正式 `system.img`，已刷入并校验）

- 已刷入并完成完整 SHA-256 回读校验：
  - `boot.img`（`mmcblk0p26`，`9105408` B）：`12f7ae7b17ac0c7af8aad59240d20f898283fe69c2eec64a37604efce04477fd`
  - `system.raw.img`（`mmcblk0p29`，`838860800` B）：`cba66556c4b96aaf666f7efafbe1f8014ce696a958a3a661c8023e262e37f8e1`
- 本轮修复与新特性：
  - `kernel-4.9/sound/soc/msm/msm8952.c`：将未使用的 `wsa_prefix`/`wsa_str`/`wsa_prefix_str`/`temp_str` 纳入 `#ifdef CONFIG_SND_SOC_WSA881X_ANALOG`，实现零警告编译。
  - `kernel-4.9/drivers/media/platform/msm/camera_v2/{camera/camera.c,msm.c}`：为 `VFL_TYPE_GRABBER` 设备补齐 `device_caps = V4L2_CAP_VIDEO_CAPTURE_MPLANE | V4L2_CAP_STREAMING`，并在 `camera_v4l2_querycap` 填充 `driver`/`card`，消除 Linux 4.9 `v4l_querycap` 的 `Bad caps` 告警。
  - `kernel-4.9/arch/arm64/boot/dts/qcom/msm8905-nokia-argon.dts`：禁用空的 `qcom,leds@a300` 节点，消除启动时两次 `-ECHILD`（`-10`）probe 失败日志。
  - `device/nokia/argon/argon_go.mk`：补齐 `KeyChain`、`memtrack` HIDL、`debug.hwui.use_buffer_age=false`、`debug.hwui.use_partial_updates=false`、`ro.orangeos.name=OrangeOS`、`ro.orangeos.version=0.1`、`ro.keypad.form_factor=slider`。
  - `device/nokia/argon/overlay/frameworks/base/core/res/res/values/config.xml`：开启 `config_lidControlsSleep=true`、`config_lidControlsScreenLock=true`、`config_lidKeyboardAccessibility=1`，并在 `scripts/build-argon-los15.sh` 补齐同步。
  - `device/nokia/argon/bootanimation/bootanimation.zip`：替换基于 `~/project/oos` 橙片标志生成的 `240×320` 未压缩呼吸 pulse 开机动画（`154023` B）。
  - `android_dumb_apps`：OrangeOS 扁平主题、全透明沉浸式状态栏（`PixelFormat.TRANSLUCENT` + `defaultFocusHighlightEnabled=false`）、形态感知物理锁屏（滑盖/翻盖/直板，详见 [KEYPAD_APPS.md](KEYPAD_APPS.md)）。
- 开机与实测结果：
  - `sys.boot_completed=1`、`ro.orangeos.name=OrangeOS 0.1`、`ro.keypad.form_factor=slider`、`SystemUI` 直接从 `/system/priv-app/KeypadSystemUI/KeypadSystemUI.apk` 加载（已清除 `/data/app/` 旧覆盖包）；
  - `dumpsys window policy` 确认 `mLidState=1`、`mLidControlsSleep=true`、`mLidControlsScreenLock=true`、`mLidKeyboardAccessibility=1`；
  - 模拟 `ACTION_LID_STATE_CHANGED` 实测：`LID_STATE=0` 立即锁屏并显示 `Slide open to unlock`（`isStatusBarKeyguard=true`），`LID_STATE=1` 自动解锁回待机（`isStatusBarKeyguard=false`）；
  - `KeypadSystemUi` 与 `AndroidRuntime` 零报错；状态栏、待机、菜单、设置、电话、计算器均截图确认无接缝、无灰罩、无局部黑屏。

## 3. 后续待办清单

1. **硬件收尾**：
   - 验证 Android 系统提示音/媒体播放与耳机/听筒路由（`EAR_S`、`HPHL`/`HPHR`）；
   - 按需排查 `SupplicantStaIfaceHal` 私有命令返回 `FAILURE_UNKNOWN`、`Power` HAL 缺失告警、`LightsService: Light 2` 告警；
   - 排查开机 logo 后偶发花屏；
   - 按需评估是否接入 `qmuxd` + `rild`（蜂窝网络）。
2. **`android_dumb_apps` 后续优化**：
   - 实机回归锁屏 `*` 退格、电源菜单「重启到 Recovery」、通知单条删除、桌面 `1–9` 快启与待机方向键快捷入口、设置蓝牙开关及关于页面内核/IP 显示；
   - 完善通讯录中文多击/拼音输入、锁屏凭据/SIM 锁回归；
   - 可选：为 `Connections` 中的蓝牙项替换独立蓝牙矢量图标。
