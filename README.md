# Nokia 8110 4G (`argon`) — LineageOS 15.1 (Android 8.1 Go) + Linux 4.9 Port

将 **LineageOS 15.1 (Android 8.1 Go)**（品牌定制 **OrangeOS 0.1**）与 **Linux `4.9.112-argon`** 内核移植到 **Nokia 8110 4G (`argon`)**（MSM8905 / Snapdragon 205，双核 Cortex-A7 `armv7-a-neon`，512 MB RAM，240×320 `gc9305` SPI 屏）。

功能机默认单窗口，`ro.vendor.qti.sys.fw.bg_apps_limit=16` 限制后台缓存。构建与实机验收参见共享仓库 `../android_dumb_apps/docs/FEATURE_PHONE_OPTIMIZATION.md`。

## 目录结构

| 路径 | 说明 |
| --- | --- |
| `scripts/` | 内核、LineageOS、Recovery 构建与 OTA 签名脚本 |
| `device/nokia/argon/` | `los15.1/device/nokia/argon/` 源码镜像（不含 `prebuilt/` 专有闭源库） |
| `patches/los15.1/` | 对 `los15.1/` 各子仓库的本地补丁（含 `ArgonFramebuffer.{cpp,h}`） |
| `patches/kernel-4.9/` | 对 `kernel-4.9/`（基线 `1842042f`）的修改补丁、自研文件镜像与未跟踪文件清单 |
| `reference/` | 原厂内核配置参考 `argon-stock-17.00.17.01.config` |
| `docs/` | 架构说明、当前状态与待办、键盘应用集成说明、刷写与恢复指南 |

以下大体积/私密目录不纳入 Git（已在 `.gitignore` 中排除）：`backups/`、`recovery/keys/`、`recovery/android/`、`out/`、`toolchains/`、`kernel-3.18/`、`kernel-4.9/`、`los15.1/`、`device/nokia/argon/prebuilt/`。

## 当前进度摘要

- **已验证并固化（`#77` 内核 + `OrangeOS 0.1` 正式 `system.img`）**：
  - Linux `4.9.112-argon #77`（`msm8952.c` 零警告、`camera_v2` V4L2 caps 修复、禁用空 `qcom,leds@a300`、键盘 `35ms` / `20us` 防抖 DTS）；
  - 240×320 `gc9305` SPI 显示 + `OrangeOS` 呼吸开机动画；Adreno 304 直接渲染 + `debug.hwui.{use_buffer_age,use_partial_updates}=false` 消除局部黑屏与黑闪；
  - `prima` Wi-Fi (`wlan.ko`)、蓝牙 (`bt_smd`)、电池驱动 (`argon-battery`)、屏幕背光 / **按键背光（`qcom,leds@c000`）** / 手电筒 / 震动、`gpio-keys.kl`（`key 116 ENDCALL` 应用内透传 + `BACK` 回退 + 1.2s 长按回桌面）；
  - 相机预览与实拍（`KeypadCamera` `1600×1200` 实拍验证）、Modem PIL (`subsys2 ONLINE RELATED`) + `rmt_storage`、QDSP6v2 APRv3、ASoC 声卡 + 音频播放/录音（`tinyplay`/`tinycap`）、Venus H.264/VP8 720p 硬解（24/24 帧）、`memtrack` HIDL、`KeyChain`；
  - **Linux `4.9.112-argon` OrangeOS Recovery（`mmcblk0p27`）**：基于 LineageOS 15.1 Recovery + Linux `4.9.112-argon #77`（`minui` RGB565 转换 + `FBIOPAN_DISPLAY`、ConfigFS 原生 `uid=0` root ADB 与 sideload、`240×320` 橙色列表界面与物理按键导航）；
  - **100% 移除原生 AOSP 界面应用 + 浏览器 + 多语言 T9 输入法**：已彻底移除原生 `SystemUI`、`TrebuchetGo`、`Settings`、`Camera2`、`PackageInstaller`，全部由 `android_dumb_apps` 14 个模块（统一包名 `cc.jaxy.oos.*`，`systemui` 保留 `com.android.systemui`）替代（含基于单进程 **Chromium WebView `138.0.7204.63`** 的双模式功能机浏览器 `KeypadBrowser`、中/英/法/德/西/俄/日离线 T9/拼音输入法 `KeypadIME`、`KeypadSettings` 内的 `directBootAware` `FallbackHome`、连点 7 次版本号解锁开发者选项与 T9 语言管理，以及 `KeypadInstaller` 内的 OrangeOS 运行时权限弹窗 `GrantPermissionsActivity`）；内置 `NotoSansCJK-Regular.ttc` 与 `NotoColorEmoji.ttf` 完整支持中日韩文字与彩色 Emoji 渲染。
- **待收尾**：开机 logo 后偶发花屏、Android 系统提示音与耳机/听筒路由、RIL/蜂窝网络（`ro.radio.noril yes`）。详见 [docs/STATUS_AND_TODO.md](docs/STATUS_AND_TODO.md)。

## 键盘应用

功能机应用套件与独立 SystemUI 已抽离至共享仓库 `~/project/android_dumb_apps`（`git@github.com:gogogoghost/android_dump_apps.git`），供多个 LineageOS/AOSP 设备共同引用。集成方式、UI 重构与构建命令见 [键盘应用](docs/KEYPAD_APPS.md)。

## 构建命令

```bash
# 1. 仅编译 Linux 4.9.112-argon 内核、DTB 与 prima wlan.ko
./scripts/build-argon-kernel-4.9.sh

# 2. 编译内核并打包 LineageOS 15.1 boot.img 与 system.img（同步 keylayout/overlay/bootanimation）
./scripts/build-argon-los15.sh
```

构建产物位于：
- 内核：`out/argon-4.9/arch/arm/boot/zImage`、`out/argon-4.9/arch/arm/boot/dts/qcom/msm8905-nokia-argon.dtb`
- Wi-Fi 模块：`out/argon-4.9/wifi-modules/wlan.ko`
- 系统镜像：`out/argon-los15.1/build/target/product/argon/{boot.img,recovery.img,system.img}`

## 安全红线

- **切勿修改或刷写** `sbl1`、`tz`、`rpm`、`aboot`、`backups/` 以及已验证可用的 Recovery（`mmcblk0p27`）。
- 刷写 `boot`（`mmcblk0p26`）和 `system`（`mmcblk0p29`）后必须进行 **SHA-256 回读校验**。
- Recovery 下的 `dd` 在 `seek>0` 写入块设备时必须加 `conv=notrunc`（否则会报 `ftruncate: Invalid argument`）。
- `los15.1/device/nokia/argon/rootdir/init.qcom.rc` 已集成 `rmt_storage`（`class core`）并在其启动后设置 `subsys2/restart_level RELATED`、写入 `/sys/kernel/boot_adsp/boot 1`；确保 `/dev/block/bootdevice -> soc/7824900.sdhci` 软链与动态 3 MiB `rmtfs_sharedmem` 始终保持有效。
