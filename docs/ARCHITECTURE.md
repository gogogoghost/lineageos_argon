# 移植架构说明

## 1. 硬件与基线

- **设备**：Nokia 8110 4G (`argon`)
- **SoC**：Qualcomm MSM8905 / Snapdragon 205（平台标识 `msm8909`）
- **CPU / 内存**：双核 Cortex-A7 `armv7-a-neon`，512 MB RAM
- **显示**：240×320 `gc9305` SPI 命令模式面板 + MDP3
- **内核基线**：`android-msm-beluga-4.9-pie-wear-mr2`（commit `1842042f`）
- **参考内核**：`kernel-3.18`（音频 / QDSP6v2 移植来源）及原厂 `3.10.49` DT/配置
- **系统基线**：LineageOS 15.1（Android 8.1 Go，`argon_go-userdebug`，non-Treble，`/system/vendor`）

## 2. 内核子系统改动概览（`kernel-4.9`）

详见 `patches/kernel-4.9/tracked-changes.patch` 与 `patches/kernel-4.9/untracked-files.txt`。

- **设备树与板级配置**
  - `arch/arm/configs/argon_defconfig`
  - `arch/arm64/boot/dts/qcom/msm8905-nokia-argon.dts`（含电池、相机、SPI 屏、`&{/soc}/sound` 节点及动态 3 MiB `rmtfs_sharedmem`）
  - `arch/arm64/boot/dts/qcom/msm-pm8909.dtsi`、`msm8909-pm8909.dtsi`、`msm8909-pm8909-pm.dtsi`
  - `arch/arm64/boot/dts/qcom/spi-panel-gc9305-qvga-cmd.dtsi`
- **显示与图形**
  - `drivers/video/fbdev/msm/{mdp3.c,mdp3_ctrl.c,mdss_spi_panel.c,mdss_smmu.c}` 与 `fbmem.c`（`mdp3_ctrl.c:1785` 的 `argon_spi_kickoff` 已降为 `pr_debug`）
  - `drivers/gpu/msm/adreno_a3xx.c`、`drivers/iommu/qcom-smmu-context.c`、`drivers/dma-buf/sync_file.c`
- **相机（3.10 Legacy 用户态 ABI 兼容）**
  - `drivers/media/platform/msm/camera_v2/msm_buf_mgr/msm_generic_buf_mgr.c`：32-bit 24B `msm_legacy_buf_mngr_info` ioctl 转换
  - `drivers/media/platform/msm/camera_v2/isp/msm_isp_util_32.c`：VFE32 legacy ioctl 转换（`REQUEST_STREAM`、`LEGACY_ENQUEUE_BUF`、`LEGACY_CFG_STREAM`、`LEGACY_INPUT_CFG`、`LEGACY_CFG_STATS_STREAM`、`LEGACY_UPDATE_STREAM`、`LEGACY_AXI_HALT`）
- **视频解码（Venus）**
  - `drivers/media/platform/msm/vidc_3x/*` 与 DT `qcom,venus-legacy-hfi` / `qcom,venus-legacy-v4l2`
- **无线 / 电池 / 灯光 / 按键**
  - `drivers/staging/prima/`（编译为外部 `wlan.ko` 模块）、`drivers/soc/qcom/wcnss/wcnss_wlan.c`
  - `drivers/power/supply/qcom/argon-battery.c`
  - `drivers/leds/leds-argon-torch.c`
  - `drivers/input/keyboard/matrix_keypad.c`
- **Modem / QDSP6v2 APR（自 `kernel-3.18` 移植）**
  - `drivers/soc/qcom/qdsp6v2/{apr.c,apr_v3.c,apr_tal.c,adsp-loader.c,msm_audio_ion.c,voice_svc.c}`
  - MSM8909 上无独立 `adsp.mdt`，QDSP6 音频 DSP 运行于 `modem` 镜像中（DT `qcom,proc-img-to-load = "modem"`），通过 `CONFIG_MSM_QDSP6_APRV3=y` 通信。
  - `msm_audio_ion.c`：适配 4.9 的 `ion_import_dma_buf_fd()`，并保护旧版 `qcom_iommu.h`（MSM8909 DT 未启用音频 SMMU）。
  - `adsp-loader.c`：在 `apr_set_modem_state(APR_SUBSYS_LOADED)` 后调用 `bus_rescan_devices(&platform_bus_type)`，触发延迟探测的 WCD 与声卡重新 probe。
- **MSM8909 音频（自 `kernel-3.18` 移植）**
  - `sound/soc/codecs/{msm8x16-wcd*,msm8916-wcd-irq*,wcd-mbhc-v2*,wcdcal-hwdep*,msm_stub.c}`
  - `sound/soc/msm/{msm8952.c,msm-audio-pinctrl*,msm-dai-fe.c,msm-pcm-hostless.c,qdsp6v2/*}`
  - 适配要点：
    - 4.9 下 `pmic-spmi`（MFD）通过 `of_platform_populate()` 创建子节点，因此 `msm8x16-wcd` 与 `msm8916-wcd-irq` 从 `spmi_driver` 转为 `platform_driver`，寄存器访问改为父设备 `regmap`（`PMIC_MBG_OK` 跨越至 SID 0 时用 `spmi_ext_register_readl`）。
    - ASoC 3.18→4.9 API 迁移：`be_id`→`id`、`dai->card`→`dai->component->card`、`w->codec`→`snd_soc_dapm_to_codec(w->dapm)`、`codec->dapm`→`snd_soc_codec_get_dapm(codec)`、`dapm_kcontrol_get_wlist`→`snd_soc_dapm_kcontrol_widget`、`.compress_dai = 1`→`.compress_new = snd_soc_new_compress`、`snd_soc_jack_new`→`snd_soc_card_jack_new`、`regulator_set_optimum_mode`→`regulator_set_load`、`snd_soc_codec_driver.component_driver`。
    - `msm8952.c` 中 `LPASS_BE_QUIN_MI2S_TX/RX` 从 `msm-dai-q6-mi2s.5` 修正为 `msm-dai-q6-mi2s.4`（匹配 `msm8909.dtsi` 的 `dai_mi2s4`）。

## 3. LineageOS 15.1 用户态改动

补丁位于 `patches/los15.1/`：

- `frameworks_native.patch` + `ArgonFramebuffer.{cpp,h}`：240×320 SPI 屏帧缓冲与 HWC1 适配
- `frameworks_base.patch`：按键、手电筒、`Settings` 与 WebView 适配
- `hardware_libhardware.patch`：Gralloc framebuffer/mapper 与 vibrator 适配
- `hardware_interfaces.patch`：Legacy Camera HAL 1.0 `sGetArgonMemory` 修复
- `hardware_qcom_audio-caf_msm8916.patch`：`hw_info.c` 增加 `msm8909-skub-snd-card` 识别
- `packages_apps_Trebuchet.patch`：启动器编译调整
- `system_core.patch`：`init` 启动与属性/日志适配
- `vendor_lineage.patch`：`qcom_target.mk` 仅在 `qcom-audio` 未预设时设置默认路径，允许设备树单独选用 `hardware/qcom/audio-caf/msm8916` 而不启用全局 `BOARD_USES_QCOM_HARDWARE`（避免与预编译图形/BT/Wi-Fi 模块冲突）

设备树 `device/nokia/argon/`：
- `BoardConfig.mk`：启用 `BOARD_USES_ALSA_AUDIO := true` 并指定 `qcom-audio` 为 `hardware/qcom/audio-caf/msm8916`
- `Android.mk`：在 `TARGET_PREBUILT_KERNEL` 模式下提供 `INSTALLED_KERNEL_HEADERS`（从 `../kernel-4.9` 执行 `headers_install`）
- `argon_go.mk`：构建 `audio.primary.msm8909`、`tinymix`、`tinyplay`、`tinycap`，安装原厂 `mixer_paths.xml`（已按 3.18/4.9 控件名修正）、`audio_platform_info.xml`、`audio_policy.conf`，以及原厂 `rmt_storage` 与其 4 个 QMI 依赖库
- `rootdir/init.qcom.rc`：修复 `/dev/block/bootdevice` 软链至 `soc/7824900.sdhci`，开机自动启动 `rmt_storage` 并在运行后触发 `subsys2/restart_level RELATED` 与 `boot_adsp`
