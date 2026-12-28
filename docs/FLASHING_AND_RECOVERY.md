# 分区表、刷写与恢复指南

## 1. 关键分区（Nokia 8110 4G）

| 分区 | 挂载点 / 用途 | 注意事项 |
| --- | --- | --- |
| `/dev/block/mmcblk0p21` | `/firmware` (vfat, ro) | 含 `modem.mdt`/`modem.b*` 等基带与 QDSP6 固件 |
| `/dev/block/mmcblk0p26` | `boot` (26,165,248 B) | 可在 Android 或 Recovery 下刷写 |
| `/dev/block/mmcblk0p27` | `recovery` (26,214,400 B) | **禁止修改**（已验证可用的恢复镜像） |
| `/dev/block/mmcblk0p28` | `/persist` (ext4, ro) | Wi-Fi 校准 `WCNSS_qcom_wlan_nv.bin` 等 |
| `/dev/block/mmcblk0p29` | `/system` (838,860,800 B) | **仅在 Recovery 下未挂载时刷写** |
| `/dev/block/mmcblk0p30` | `/cache` (209,715,200 B) | 日志 `/cache/argon-logcat.txt` |
| `/dev/block/mmcblk0p32` | `/data` (2,634,006,016 B) | 用户数据 |

**绝对不要触碰**：`sbl1`、`tz`、`rpm`、`aboot`、`backups/`、`recovery/keys/`。

## 2. 刷写 `boot.img`

```bash
sha256sum out/argon-los15.1/build/target/product/argon/boot.img
SIZE=$(stat -c %s out/argon-los15.1/build/target/product/argon/boot.img)
BLOCKS=$(( (SIZE + 4095) / 4096 ))

# 在 Recovery 下（/tmp 为 tmpfs，约 196 MB）
adb push out/argon-los15.1/build/target/product/argon/boot.img /tmp/boot.img
adb shell "/sbin/su -c 'dd if=/tmp/boot.img of=/dev/block/mmcblk0p26 bs=4096 && sync && dd if=/dev/block/mmcblk0p26 bs=4096 count=$BLOCKS 2>/dev/null | sha256sum'"
```

> Recovery 下的 `head` 不支持 `-c`，回读校验请统一使用 `dd ... count=N | sha256sum`。

## 3. 刷写 `system.img`（sparse → raw）

`build-argon-los15.sh` 生成的 `system.img` 是 Android sparse 镜像，**绝不能直接 `dd` 到 `mmcblk0p29`**。

```bash
# 1. 转换为 800 MB raw ext4 镜像
./out/argon-los15.1/build/host/linux-x86/bin/simg2img \
    out/argon-los15.1/build/target/product/argon/system.img \
    out/argon-los15.1/build/target/product/argon/system.raw.img
sha256sum out/argon-los15.1/build/target/product/argon/system.raw.img

# 2. Recovery 下 /tmp 只有 196 MB 且当前 /sbin/su 下 mount /data 会返回 EPERM，
#    因此将 system.raw.img 切分为 8 个 100 MB 分片顺序写入，注意必须加 conv=notrunc！
split -b 104857600 -d -a 1 out/argon-los15.1/build/target/product/argon/system.raw.img /tmp/syschunks/part
for i in 0 1 2 3 4 5 6 7; do
    seek=$((i * 100))
    adb push "/tmp/syschunks/part${i}" /tmp/syspart
    adb shell "/sbin/su -c 'dd if=/tmp/syspart of=/dev/block/mmcblk0p29 bs=1048576 seek=${seek} conv=notrunc && rm /tmp/syspart'"
done
adb shell "/sbin/su -c 'sync && dd if=/dev/block/mmcblk0p29 bs=1048576 count=800 2>/dev/null | sha256sum'"
```

> 关键坑：`dd` 在 `seek>0` 写入块设备时若不带 `conv=notrunc`，会报 `dd: ftruncate: Invalid argument` 导致第 1–7 片未写入。

## 4. 异常恢复

- 若 `adb reboot recovery` 后设备进入 `05c6:900e (QHSUSB__BULK)`，扣电池或长按电源键断电重启，按**音量上 + 电源键**即可回到 Recovery。
- 当前 Recovery (`3.10.49`) 下可通过 `/sbin/su` 获取 root 执行 `dd` 与校验。
