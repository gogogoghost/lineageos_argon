# 当前状态与后续待办

更新时间：2026-12-28

## 1. 功能状态矩阵

| 模块 | 状态 | 备注 |
| --- | --- | --- |
| Linux `4.9.112-argon` 启动 | 已验证 | `#72` 正常启动至用户态 |
| Recovery (`mmcblk0p27`) | 已验证 | 原厂 3.10.49 内核，带 `/sbin/su` 与 ADB |
| 240×320 `gc9305` SPI 显示 | 已验证 | 画面正常，开机 logo 后偶发花屏及 `mdp3_ctrl.c:1785` 日志刷屏待收尾 |
| Adreno 304 GPU / EGL / Gralloc | 已验证 | 使用原厂预编译用户态库 |
| Wi-Fi (`prima` `wlan.ko`) | 已集成 | 编译及安装流程已打通 |
| Bluetooth (`bt_smd`) | 已集成 | 设备树 `bluetooth/bt_smd.c` 与 HIDL 1.0 |
| 电池 / 背光 / 手电筒 / 震动 / 按键 | 已验证 | `argon-battery`、`lights.argon`、`leds-argon-torch` |
| 相机预览 | 已验证 | `#68` + `camera.device@1.0-impl.so` `sGetArgonMemory` 修复，已通过 `ArgonCameraTest` 实测；最新 `system.img` 已固化该修复 |
| Modem PIL (`subsys2`) | 部分验证 | 手动 `boot_adsp` 可进入 `ONLINE`，但无 `rmt_storage` 时约 50–60 秒后疑似触发 SSR/断连 |
| QDSP6v2 APR / ASoC 声卡 | 阻塞中 | `msm8952-asoc-wcd`、`msm8x16_wcd` (`cajon_vifeedback`)、`msm-pcm-routing` 均已 probe；因 modem 未创建 `apr_audio_svc`，报 `apr_tal:open timeout` |
| 音频 HAL (`audio.primary.msm8909`) | 已编译刷入 | 已随 `system.raw.img` 刷入并通过 SHA-256 校验，待声卡就绪后实测 |
| Venus 硬件视频解码 | 待实测 | 驱动与固件已集成，待确认 `/dev/video32` 与 OMX 解码 |
| RIL / 蜂窝网络 | 未开始 | `init.qcom.rc` 当前设置 `ro.radio.noril yes` |

## 2. 最新一次联调关键证据（`#72`）

- `boot.img`（`2070576bfee0f12e1bf4579f938ef2e3ed892d42193b01e859e5d14d91d6ac03`）与 `system.raw.img`（`5a861df27d36244f6e5c9c94978c5ba2544a394e11cbfcc377d4f140c82941cb`）均已通过 SHA-256 回读校验。
- `dmesg` 确认 `mi2s.5 not registered` 已消除，驱动推进至 `q6afe` 注册 APR 句柄阶段：
  - `apr_tal:open timeout`
  - `APR: Unable to open handle`
  - `afe_q6_interface_prepare: Unable to register AFE`
- `/sys/kernel/debug/smd/ch` 显示 `APPS <-> MDMSW` 仅有：
  - `IPCRTR`：`OPENED`
  - `SSM_RTR_MODEM_APPS`：`OPENING`
  - 无 `apr_audio_svc` / `apr_voice_svc`
- `ps -A` 中无 `rmt_storage`。
- 原厂 `out/stock-system/system.img` `/bin/` 中包含：`irsc_util`、`netmgrd`、`qmuxd`、`qseecomd`、`radish`、`rild`、`rmt_storage`。
- 两个已知的 DT 差异待对齐：
  - 原厂 `stock_match_33.dts` 中 `qcom,rmtfs_sharedmem` 大小为 `0x300000`；当前 `kernel-4.9/arch/arm64/boot/dts/qcom/msm8909.dtsi:952` 为 `reg = <0x87c00000 0xe0000>`。
  - `wcd-spmi-core` 报 `Error: regulator not found:cdc-vdd-spkdrv`（仅告警，需确认外部/内部 speaker 供电需求）。

## 3. 回家后的下一步清单

1. **先确保设备稳定**：基于已注释掉自动 `write /sys/kernel/boot_adsp/boot 1` 的 [init.qcom.rc](../device/nokia/argon/rootdir/init.qcom.rc) 重新打包/更新 `boot.img`，保证开机稳定留在 ADB。
2. **接入 `rmt_storage`**：
   - 检查/对齐 `qcom,rmtfs_sharedmem` DT 大小（`0x300000`）与 `rmtfs` 内存区域；
   - 从原厂系统提取或编译兼容的 `rmt_storage`（必要时排查 `qseecomd`、`irsc_util`、`qmuxd` 依赖）；
   - 先启动 `rmt_storage`，再手动执行 `echo 1 > /sys/kernel/boot_adsp/boot`，检查 `/sys/kernel/debug/smd/ch` 是否出现 `apr_audio_svc` / `apr_voice_svc`。
3. **验证音频**：
   - 确认 `/proc/asound/cards` 出现 `msm8909-skub-snd-card`、`tinymix` 正常列出控件；
   - 测试 `tinyplay` / Android 系统提示音播放与 `tinycap` 录音；
   - 按需检查 `cdc-vdd-spkdrv` 与 `mixer_paths.xml` 路径名称匹配情况。
4. **验证相机持久化与 Venus 硬解**：
   - 不依赖 bind-mount 直接跑 `ArgonCameraTest`；
   - 验证 `/dev/video32`（`subsys0/venus ONLINE`）与 OMX H.264 解码。
5. **收尾清理**：
   - 将 `kernel-4.9/drivers/video/fbdev/msm/mdp3_ctrl.c:1785` 的 `argon_spi_kickoff` 日志级别从 `pr_info_ratelimited` 降为 `pr_debug`；
   - 清理 `msm8952.c` 中未使用的 `wsa_*` 变量警告；
   - 排查开机 logo 后花屏与少量 HAL 告警（Power / memtrack / Lights / `setSuspendModeEnabled`）；
   - 评估并按需启用 `qmuxd` + `rild`（蜂窝网络）。
