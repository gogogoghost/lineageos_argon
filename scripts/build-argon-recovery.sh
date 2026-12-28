#!/usr/bin/env bash
set -eo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
android="$root/recovery/android"
device="$android/device/nokia/argon"
boot="$root/out/argon-3.18/arch/arm/boot"
destination="$root/out/argon-recovery"
keys="$root/recovery/keys"

if [[ ! -f "$android/build/envsetup.sh" ]]; then
    printf '%s\n' 'Sync the Lineage Recovery source before building.' >&2
    exit 1
fi

export JAVA_HOME="$root/toolchains/argon-openjdk8"
export PATH="$JAVA_HOME/bin:$root/toolchains/argon-python2/bin:$PATH"
export LD_LIBRARY_PATH="$root/toolchains/argon-host-libs/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export OUT_DIR="$destination/build"
mkdir -p -- "$destination" "$device/recovery/root"

if [[ -z "${ARGON_RECOVERY_KERNEL:-}" ]]; then
    # Argon's original bootloader is expected to pass an appended DTB to Linux.
    cat "$boot/zImage" "$boot/dts/qcom/msm8905-nokia-argon.dtb" > "$destination/kernel-3.18-dtb"
    ARGON_RECOVERY_KERNEL="$destination/kernel-3.18-dtb"
fi
export ARGON_RECOVERY_KERNEL
[[ -s "$ARGON_RECOVERY_KERNEL" ]]

adb_pubkey="${ARGON_RECOVERY_ADB_PUBLIC_KEY:-${ANDROID_USER_HOME:-$HOME/.android}/adbkey.pub}"
if [[ ! -s "$adb_pubkey" ]]; then
    printf 'ADB public key not found at %s\n' "$adb_pubkey" >&2
    exit 1
fi
awk 'NR == 1 && NF { print $1 }' "$adb_pubkey" > "$device/recovery/root/adb_keys"
[[ -s "$device/recovery/root/adb_keys" ]]

export ARGON_RECOVERY_OTA_KEY="${ARGON_RECOVERY_OTA_KEY:-$keys/argon-ota}"
if [[ ! -s "$ARGON_RECOVERY_OTA_KEY.x509.pem" ]]; then
    if [[ "$ARGON_RECOVERY_OTA_KEY" != "$keys/argon-ota" || -e "$ARGON_RECOVERY_OTA_KEY.pk8" ]]; then
        printf '%s\n' 'Expected a matching Argon OTA certificate and private key.' >&2
        exit 1
    fi
    (
        umask 077
        mkdir -p -- "$keys"
        openssl req -new -x509 -newkey rsa:2048 -sha256 -noenc -days 3650 \
            -subj '/CN=Argon development OTA/' -keyout "$keys/argon-ota.pem" \
            -out "$ARGON_RECOVERY_OTA_KEY.x509.pem" 2> "$keys/generation.log"
        openssl pkcs8 -topk8 -inform PEM -outform DER -nocrypt \
            -in "$keys/argon-ota.pem" -out "$ARGON_RECOVERY_OTA_KEY.pk8"
    )
fi

cd -- "$android"
source build/envsetup.sh
lunch argon_recovery-userdebug
m -j"${ARGON_RECOVERY_JOBS:-$(nproc)}" recoveryimage

install -m 0644 "$OUT_DIR/target/product/argon/recovery.img" "$destination/argon-recovery.img"
