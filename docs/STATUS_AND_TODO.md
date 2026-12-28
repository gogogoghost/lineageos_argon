# 当前状态与后续待办

更新时间：2026-12-28

## 1. 功能状态矩阵

| 模块 | 状态 | 备注 |
| --- | --- | --- |
| Linux `4.9.112-argon` 启动 | 已验证 | `#73` 稳定启动至用户态 |
| Recovery (`mmcblk0p27`) | 已验证 | 原厂 3.10.49 内核，带 `/sbin/su` 与 ADB |
| 240×320 `gc9305` SPI 显示 | 已验证 | 画面正常；已将 `mdp3_ctrl.c:1785` 的 `argon_spi_kickoff` 降级为 `pr_debug`；开机 logo 后偶发花屏待收尾 |
| Adreno 304 GPU / EGL / Gralloc | 已验证 | 使用原厂预编译用户态库 |
| Wi-Fi (`prima` `wlan.ko`) | 已集成 | 编译及安装流程已打通 |
| Bluetooth (`bt_smd`) | 已集成 | 设备树 `bluetooth/bt_smd.c` 与 HIDL 1.0 |
| 电池 / 背光 / 手电筒 / 震动 / 按键 | 已验证 | `argon-battery`、`lights.argon`、`leds-argon-torch` |
| 相机预览 | 已验证 | `#68` + `camera.device@1.0-impl.so` `sGetArgonMemory` 修复已固化至 `system.img`；`Camera2` 启动需 `ACCESS_FINE_LOCATION` 权限，退出时 `camera.msm8909.so` 会等待不存在的 `display.qservice` 约 5 秒 |
| Modem PIL (`subsys2`) + `rmt_storage` | 已验证 | `rmt_storage` 与 4 个 QMI 依赖已固化至 `/vendor/`；开机自动拉起 `rmt_storage`、将 `subsys2/restart_level` 设为 `RELATED` 并触发 `boot_adsp`，`modem=ONLINE`、`apr_audio_svc` `OPENED` |
| QDSP6v2 APRv3 / ASoC 声卡 | 已验证 | 开机自动注册 `msm8909-skub-snd-card`（`card 0`）、`Headset Jack` / `Button Jack`；`mixer_paths.xml` 已修正，`audio_route` **0 报错** |
| 音频 HAL + 播放/录音 | 已验证 | 开机自动 `Loaded primary audio interface`；`tinyplay` 440 Hz 测试音用户已确认**听到声音**；`tinycap` 实测采到真实信号（`rms=115.6`） |
| Venus 硬件视频解码 | 部分验证 | `OMX.qcom.video.decoder.{avc,vp8}` `component_init` 成功，`/dev/video32` 与 `/dev/video33` 已就绪，待做完整帧解码验证 |
| RIL / 蜂窝网络 | 未开始 | `init.qcom.rc` 当前设置 `ro.radio.noril yes` |

## 2. 最新验证记录（`#73`，已固化并自动拉起）

- 已刷入并完成完整 SHA-256 回读校验：
  - `boot.img`（`mmcblk0p26`，`9101312` B）：`cd595852ad8862115da2a419e9b75098255c04b85c1fbbdae29f4d69de82c07d`
  - `system.raw.img`（`mmcblk0p29`，`838860800` B）：`efff02ffdd2472b5bd358388202248352f3234eeb601d0c86835011ec48d475b`
- 关键修复：
  - `msm8905-nokia-argon.dts`：将 `&{/soc/qcom,rmtfs_sharedmem@87c00000}` 改为动态 3 MiB（`reg = <0x0 0x300000>`），匹配原厂 `stock_match_33.dts`（固定 `0x87c00000` 扩至 `0x300000` 会触发硬重启）；移除未使用的 `qcom,oembackup_sharedmem@0`。
  - `init.qcom.rc`：修复 `/dev/block/bootdevice` 软链（`soc.0/7824900.sdhci` → `soc/7824900.sdhci`）；新增 `service rmt_storage /vendor/bin/rmt_storage`（`class core`），在 `on property:init.svc.rmt_storage=running` 中设置 `subsys2/restart_level RELATED` 并写入 `/sys/kernel/boot_adsp/boot 1`。
  - `argon_go.mk`：新增 `rmt_storage` 及其依赖库 `libqmi_csi.so`、`libqmi_common_so.so`、`libqmi_encdec.so`、`libsmemlog.so`（来自原厂系统，存放于未入库的 `device/nokia/argon/prebuilt/modem/`）。
  - `mixer_paths.xml`：修复 3.10 → 3.18/4.9 控件名与枚举值差异（`TTY Mode` `OFF`、`EAR_S`、`SPK`、`Internal BTSCO SampleRate` `BTSCO_RATE_{8,16}KHZ`、`PRI_MI2S_RX Port Mixer INTERNAL_BT_SCO_TX`、`MultiMedia6`、`PRI_MI2S_RX_DL_HL Switch`），移除不存在的 `HPHL/HPHR Volume`、`RX1/RX2 MIX2 INP2`、`LSM1..5 MUX`。
  - `mdp3_ctrl.c:1785`：`argon_spi_kickoff` 由 `pr_info_ratelimited` 降级为 `pr_debug`。
- 开机自动验证结果：
  - `sys.boot_completed=1`，`rmt_storage` 自动运行（PID 311，降权至 `nobody`）。
  - `subsys1 wcnss ONLINE`、`subsys2 modem ONLINE RELATED`。
  - `smd/ch` 显示 `IPCRTR` 与 `apr_audio_svc` 均为 `OPENED`。
  - `dmesg` 显示 `apr_tal:Modem Is Up`，注册 `msm8909-skub-snd-card`（`card 0`）、`Headset Jack`（`input4`）、`Button Jack`（`input5`）。
  - `/cache/argon-logcat.txt` 显示 `AudioFlinger: loadHwModule() Loaded primary audio interface, handle 10`，且 `audio_route` **零错误**。
- 实测音频：
  - `tinyplay` 播放 440 Hz 48 kHz 16-bit 立体声测试音（`PRI_MI2S_RX Audio Mixer MultiMedia1 = 1`、`RX3 MIX1 INP1 = RX1`、`SPK = Switch`、`Ext Spk Switch = On`、`Speaker Boost = ENABLE`、`RX1 Digital Volume = 95`），用户确认**听到声音**。
  - `tinycap` 录音（`MultiMedia1 Mixer TERT_MI2S_TX = 1`、`DEC1 MUX = ADC1`、`ADC1 Volume = 12`），`94208` 帧，`min=-451 max=536 rms=115.6 nonzero=93683/94208`。

## 3. 恢复工作后的待办清单（当前已暂停）

1. **验证相机 `Camera2` 与 `ArgonCameraTest`**：排查 `Camera2` 退出时等待 `display.qservice` 超时及 `v4l_querycap` 告警，验证持久化后的 `camera.device@1.0-impl.so`。
2. **验证 Venus 完整解码**：跑通 `argon-720p-avc.mp4` / `argon-720p-vp8.webm` 实帧解码测试。
3. **音频细节收尾**：
   - 验证 Android 系统提示音/媒体播放与耳机/听筒路由（`EAR_S`、`HPHL`/`HPHR`）；
   - 按需排查 `q6asm_callback cmd=0x10bcd err=0x1`（ACDB 未加载）、`loadHwModule() error -22`（`usb`/`r_submix`）；
   - 清理 `msm8952.c` 未使用的 `wsa_*` 编译警告。
4. **其他收尾**：
   - 排查开机 logo 后偶发花屏及少量 HAL 告警（Power / memtrack / Lights / `setSuspendModeEnabled`）；
   - 清理设备 `/data/local/tmp/` 临时测试文件；
   - 按需评估是否接入 `qmuxd` + `rild`（蜂窝网络）。
