# Nokia 8110 4G (`argon`) — LineageOS 15.1 (Android 8.1 Go) + Linux 4.9 Port

将 **LineageOS 15.1 (Android 8.1 Go)** 与 **Linux `4.9.112-argon`** 内核移植到 **Nokia 8110 4G (`argon`)**（MSM8905 / Snapdragon 205，双核 Cortex-A7 `armv7-a-neon`，512 MB RAM，240×320 `gc9305` SPI 屏）。

## 目录结构

| 路径 | 说明 |
| --- | --- |
| `scripts/` | 内核、LineageOS、Recovery 构建与 OTA 签名脚本 |
| `device/nokia/argon/` | `los15.1/device/nokia/argon/` 源码镜像（不含 `prebuilt/` 专有闭源库） |
| `patches/los15.1/` | 对 `los15.1/` 各子仓库的本地补丁（含 `ArgonFramebuffer.{cpp,h}`） |
| `patches/kernel-4.9/` | 对 `kernel-4.9/`（基线 `1842042f`）的修改补丁、自研文件镜像与未跟踪文件清单 |
| `reference/` | 原厂内核配置参考 `argon-stock-17.00.17.01.config` |
| `docs/` | 架构说明、当前状态与待办、刷写与恢复指南 |

以下大体积/私密目录不纳入 Git（已在 `.gitignore` 中排除）：`backups/`、`recovery/keys/`、`recovery/android/`、`out/`、`toolchains/`、`kernel-3.18/`、`kernel-4.9/`、`los15.1/`、`device/nokia/argon/prebuilt/`。

## 当前进度摘要

- **已跑通并固化**：Linux `4.9.112-argon #73` 启动、LineageOS 15.1 开机、240×320 `gc9305` SPI 显示与开机动画、Adreno 304 EGL/Gralloc、`prima` Wi-Fi (`wlan.ko`)、蓝牙 (`bt_smd`)、电池驱动 (`argon-battery`)、背光/手电筒/震动、物理按键、相机预览（`ArgonCameraTest` 30fps 流，`camera.device@1.0-impl.so` 已固化）、Modem PIL (`subsys2 ONLINE RELATED`) + `rmt_storage` 自动拉起、QDSP6v2 APRv3 (`apr_audio_svc OPENED`)、`msm8909-skub-snd-card` 声卡、`audio.primary.msm8909.so` 自动加载（`audio_route` 0 报错）、`tinyplay` 扬声器出声（用户已确认）及 `tinycap` 录音（`rms=115.6`）。
- **部分验证 / 待收尾**：Venus 硬解（`OMX.qcom.video.decoder.{avc,vp8}` `component_init` 成功，待完整帧解码验证）、`Camera2` 退出等待 `display.qservice` 超时、开机 logo 后偶发花屏、Android 系统提示音与耳机/听筒路由测试、RIL/蜂窝网络（`ro.radio.noril yes`）。详见 [docs/STATUS_AND_TODO.md](docs/STATUS_AND_TODO.md)。

## 键盘应用

功能机应用套件与独立 SystemUI 已抽离至共享仓库 `~/project/android_dumb_apps`，供多个 LineageOS/AOSP 设备共同引用。集成方式、UI 重构与构建命令见 [键盘应用](docs/KEYPAD_APPS.md)。

## 构建命令

```bash
# 1. 仅编译 Linux 4.9.112-argon 内核、DTB 与 prima wlan.ko
./scripts/build-argon-kernel-4.9.sh

# 2. 编译内核并打包 LineageOS 15.1 boot.img 与 system.img
./scripts/build-argon-los15.sh
```

构建产物位于：
- 内核：`out/argon-4.9/arch/arm/boot/zImage`、`out/argon-4.9/arch/arm/boot/dts/qcom/msm8905-nokia-argon.dtb`
- Wi-Fi 模块：`out/argon-4.9/wifi-modules/wlan.ko`
- 系统镜像：`out/argon-los15.1/build/target/product/argon/{boot.img,system.img}`

## 安全红线

- **切勿修改或刷写** `sbl1`、`tz`、`rpm`、`aboot`、`backups/` 以及已验证可用的 Recovery（`mmcblk0p27`）。
- 刷写 `boot`（`mmcblk0p26`）和 `system`（`mmcblk0p29`）后必须进行 **SHA-256 回读校验**。
- Recovery 下的 `dd` 在 `seek>0` 写入块设备时必须加 `conv=notrunc`（否则会报 `ftruncate: Invalid argument`）。
- `los15.1/device/nokia/argon/rootdir/init.qcom.rc` 已集成 `rmt_storage`（`class core`）并在其启动后设置 `subsys2/restart_level RELATED`、写入 `/sys/kernel/boot_adsp/boot 1`；确保 `/dev/block/bootdevice -> soc/7824900.sdhci` 软链与动态 3 MiB `rmtfs_sharedmem` 始终保持有效。
