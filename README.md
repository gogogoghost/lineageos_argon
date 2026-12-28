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

- **已跑通**：Linux `4.9.112-argon` 启动、LineageOS 15.1 开机、240×320 `gc9305` SPI 显示与开机动画、Adreno 304 EGL/Gralloc、`prima` Wi-Fi (`wlan.ko`)、蓝牙 (`bt_smd`)、电池驱动 (`argon-battery`)、背光/手电筒/震动、物理按键、相机预览（`ArgonCameraTest` 30fps 流）、Modem PIL (`subsys2 ONLINE`)。
- **已编译并待联调**：
  - QDSP6v2 APRv3 / `adsp-loader` / `msm_audio_ion` / `voice_svc`（`drivers/soc/qcom/qdsp6v2/`）
  - PM8909 WCD 编解码器（`msm8x16-wcd` / `msm8916-wcd-irq` / `wcd-mbhc-v2` / `wcdcal-hwdep`）与 `msm8952` + `qdsp6v2` ASoC 驱动
  - `audio.primary.msm8909.so`（基于 `hardware/qcom/audio-caf/msm8916`）、`tinymix` / `tinyplay` / `tinycap` 与原厂 `mixer_paths.xml` / `audio_platform_info.xml` / `audio_policy.conf`
- **当前阻塞点**：`msm8952-asoc-wcd`、`msm8x16_wcd`（`cajon_vifeedback`）和 `msm-pcm-routing` 已成功 probe，但用户空间尚未启动 `rmt_storage`，modem 未打开 `apr_audio_svc` / `apr_voice_svc` SMD 通道，导致 `apr_tal:open timeout`。详见 [docs/STATUS_AND_TODO.md](docs/STATUS_AND_TODO.md)。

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
- `los15.1/device/nokia/argon/rootdir/init.qcom.rc` 已暂时注释掉自动 `write /sys/kernel/boot_adsp/boot 1`，在 `rmt_storage` 接入前不要在开机时自动拉起 modem。
