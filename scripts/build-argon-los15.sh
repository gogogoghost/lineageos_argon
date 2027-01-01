#!/usr/bin/env bash
set -eo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
android="$root/los15.1"
destination="$root/out/argon-los15.1"
dumb_apps=${ANDROID_DUMB_APPS_DIR:-"$(dirname -- "$root")/android_dumb_apps"}

kernel_out=${ARGON_KERNEL_OUT:-"$root/out/argon-4.9"}
mkdir -p -- "$destination"
ARGON_KERNEL_OUT="$kernel_out" "$root/scripts/build-argon-kernel-4.9.sh"
export ARGON_LOS15_KERNEL_MODULE_DIR="$kernel_out/wifi-modules"
export ARGON_LOS15_KERNEL_IMAGE="$destination/kernel-4.9-dtb"
cat -- "$kernel_out/arch/arm/boot/zImage" \
    "$kernel_out/arch/arm/boot/dts/qcom/msm8905-nokia-argon.dtb" > "$ARGON_LOS15_KERNEL_IMAGE.tmp"
if cmp -s -- "$ARGON_LOS15_KERNEL_IMAGE.tmp" "$ARGON_LOS15_KERNEL_IMAGE"; then
    rm -- "$ARGON_LOS15_KERNEL_IMAGE.tmp"
else
    mv -- "$ARGON_LOS15_KERNEL_IMAGE.tmp" "$ARGON_LOS15_KERNEL_IMAGE"
fi

optional_parts_patch="$root/patches/los15.1/lineage_sdk_optional_parts.patch"
if ! git -C "$android/lineage-sdk" apply --reverse --check "$optional_parts_patch" 2>/dev/null; then
    git -C "$android/lineage-sdk" apply "$optional_parts_patch"
fi
direct_gpu_patch="$root/patches/los15.1/frameworks_native_argon_gpu.patch"
if ! git -C "$android/frameworks/native" apply --reverse --check "$direct_gpu_patch" 2>/dev/null; then
    git -C "$android/frameworks/native" apply "$direct_gpu_patch"
fi
recovery_patch="$root/patches/los15.1/bootable_recovery_argon.patch"
recovery_sideload_patch="$root/patches/los15.1/bootable_recovery_argon_sideload.patch"
recovery_ui_patch="$root/patches/los15.1/bootable_recovery_argon_ui.patch"
if ! git -C "$android/bootable/recovery" apply --reverse --check "$recovery_ui_patch" 2>/dev/null; then
    if ! git -C "$android/bootable/recovery" apply --reverse --check "$recovery_sideload_patch" 2>/dev/null; then
        if ! git -C "$android/bootable/recovery" apply --reverse --check "$recovery_patch" 2>/dev/null; then
            git -C "$android/bootable/recovery" apply "$recovery_patch"
        fi
        git -C "$android/bootable/recovery" apply "$recovery_sideload_patch"
    fi
    git -C "$android/bootable/recovery" apply "$recovery_ui_patch"
fi
webview_patch="$root/patches/los15.1/external_chromium_webview_extract_jni.patch"
if [[ -f "$webview_patch" ]] && ! git -C "$android/external/chromium-webview/patches" apply --reverse --check "$webview_patch" 2>/dev/null; then
    git -C "$android/external/chromium-webview/patches" apply "$webview_patch"
fi
audio_patch="$root/patches/los15.1/frameworks_base_keypad_volume.patch"
if ! git -C "$android/frameworks/base" apply --reverse --check "$audio_patch" 2>/dev/null; then
    git -C "$android/frameworks/base" apply "$audio_patch"
fi
endcall_patch="$root/patches/los15.1/frameworks_base_endcall_ime.patch"
if [[ -f "$endcall_patch" ]] && ! git -C "$android/frameworks/base" apply --reverse --check "$endcall_patch" 2>/dev/null; then
    git -C "$android/frameworks/base" apply "$endcall_patch"
fi
sigspoof_patch="$root/patches/los15.1/frameworks_base_sigspoof.patch"
if [[ -f "$sigspoof_patch" ]] && ! git -C "$android/frameworks/base" apply --reverse --check "$sigspoof_patch" 2>/dev/null; then
    git -C "$android/frameworks/base" apply "$sigspoof_patch"
fi
dsds_stats_patch="$root/patches/los15.1/frameworks_base_dsds_batterystats.patch"
if [[ -f "$dsds_stats_patch" ]] && ! git -C "$android/frameworks/base" apply --reverse --check "$dsds_stats_patch" 2>/dev/null; then
    git -C "$android/frameworks/base" apply "$dsds_stats_patch"
fi
adb_root_patch="$root/patches/los15.1/system_core_adb_user_root_toggle.patch"
if [[ -f "$adb_root_patch" ]] && ! git -C "$android/system/core" apply --reverse --check "$adb_root_patch" 2>/dev/null; then
    git -C "$android/system/core" apply "$adb_root_patch"
fi
adb_restart_patch="$root/patches/los15.1/system_core_adb_root_restart.patch"
if ! git -C "$android/system/core" apply --reverse --check "$adb_restart_patch" 2>/dev/null; then
    git -C "$android/system/core" apply "$adb_restart_patch"
fi
init_permissive_patch="$root/patches/los15.1/system_core_init_permissive_user.patch"
if [[ -f "$init_permissive_patch" ]] && ! git -C "$android/system/core" apply --reverse --check "$init_permissive_patch" 2>/dev/null; then
    git -C "$android/system/core" apply "$init_permissive_patch"
fi
system_ext4_patch="$root/patches/los15.1/system_extras_argon_ext4.patch"
if ! git -C "$android/system/extras" apply --reverse --check "$system_ext4_patch" 2>/dev/null; then
    git -C "$android/system/extras" apply "$system_ext4_patch"
fi
sparse_zeroout_patch="$root/patches/los15.1/external_e2fsprogs_sparse_zeroout.patch"
if ! git -C "$android/external/e2fsprogs" apply --reverse --check "$sparse_zeroout_patch" 2>/dev/null; then
    git -C "$android/external/e2fsprogs" apply "$sparse_zeroout_patch"
fi
install -m 0644 "$root/device/nokia/argon/argon_go.mk" "$android/device/nokia/argon/argon_go.mk"
install -m 0644 "$root/device/nokia/argon/BoardConfig.mk" "$android/device/nokia/argon/BoardConfig.mk"
install -m 0644 "$root/device/nokia/argon/manifest.xml" "$android/device/nokia/argon/manifest.xml"
install -D -m 0644 "$root/device/nokia/argon/bootanimation/bootanimation.zip" \
    "$android/device/nokia/argon/bootanimation/bootanimation.zip"
install -D -m 0644 "$root/device/nokia/argon/overlay/frameworks/base/core/res/res/values/config.xml" \
    "$android/device/nokia/argon/overlay/frameworks/base/core/res/res/values/config.xml"
install -D -m 0644 "$root/device/nokia/argon/overlay/frameworks/base/core/res/res/values/dimens.xml" \
    "$android/device/nokia/argon/overlay/frameworks/base/core/res/res/values/dimens.xml"
install -D -m 0644 "$root/device/nokia/argon/overlay/packages/services/Telecomm/res/values/config.xml" \
    "$android/device/nokia/argon/overlay/packages/services/Telecomm/res/values/config.xml"
install -D -m 0644 "$root/device/nokia/argon/overlay/packages/apps/CarrierConfig/res/xml/vendor.xml" \
    "$android/device/nokia/argon/overlay/packages/apps/CarrierConfig/res/xml/vendor.xml"
for f in gpio-keys.kl matrix_keypad.kl qpnp_pon.kl; do
    install -D -m 0644 "$root/device/nokia/argon/keylayout/$f" \
        "$android/device/nokia/argon/keylayout/$f"
done
install -D -m 0644 "$root/device/nokia/argon/rootdir/init.qcom.rc" \
    "$android/device/nokia/argon/rootdir/init.qcom.rc"
install -D -m 0644 "$root/device/nokia/argon/rootdir/init.qcom.usb.rc" \
    "$android/device/nokia/argon/rootdir/init.qcom.usb.rc"
install -D -m 0644 "$root/device/nokia/argon/etc/public.libraries.txt" \
    "$android/device/nokia/argon/etc/public.libraries.txt"
install -D -m 0644 "$root/device/nokia/argon/etc/audio_platform_info.xml" \
    "$android/device/nokia/argon/etc/audio_platform_info.xml"
python3 -c '
import pathlib, sys, xml.etree.ElementTree as ET
base_text = pathlib.Path(sys.argv[1]).read_text(encoding="utf-8")
extra_text = pathlib.Path(sys.argv[2]).read_text(encoding="utf-8")
existing_ims = set()
for apn in ET.fromstring(base_text).findall("apn"):
    types = [t.strip().lower() for t in apn.attrib.get("type", "").split(",")]
    if "ims" in types:
        existing_ims.add((apn.attrib.get("mcc", ""), apn.attrib.get("mnc", "")))
kept_lines = []
for line in extra_text.splitlines(keepends=True):
    s = line.strip()
    if s.startswith("<apn "):
        el = ET.fromstring(s)
        if (el.attrib.get("mcc", ""), el.attrib.get("mnc", "")) in existing_ims:
            continue
    kept_lines.append(line)
out = base_text.replace("</apns>", "".join(kept_lines) + "\n</apns>", 1)
ET.fromstring(out)  # validate well-formed XML
pathlib.Path(sys.argv[3]).write_text(out, encoding="utf-8")
' "$android/vendor/lineage/prebuilt/common/etc/apns-conf.xml" \
  "$root/device/nokia/argon/etc/apns-ims-global.xml" \
  "$android/device/nokia/argon/etc/apns-conf.xml"
install -D -m 0644 "$root/device/nokia/argon/rootdir/recovery.fstab" \
    "$android/device/nokia/argon/rootdir/recovery.fstab"
install -D -m 0644 "$root/device/nokia/argon/rootdir/fstab.qcom" \
    "$android/device/nokia/argon/rootdir/fstab.qcom"
if [[ -d "$root/device/nokia/argon/recovery/root" ]]; then
    mkdir -p -- "$android/device/nokia/argon/recovery/root"
    rsync -a --delete "$root/device/nokia/argon/recovery/root/" \
        "$android/device/nokia/argon/recovery/root/"
fi
install -D -m 0644 "$root/device/nokia/argon/keypad/Android.mk" "$android/device/nokia/argon/keypad/Android.mk"
rm -f -- "$android/device/nokia/argon/keypad/default-permissions-contacts.xml"
if [[ -d "$root/device/nokia/argon/ims" ]]; then
    mkdir -p -- "$android/device/nokia/argon/ims"
    rsync -a --delete "$root/device/nokia/argon/ims/" \
        "$android/device/nokia/argon/ims/"
fi
for f in Android.mk memtrack_msm.c memtrack_msm.h kgsl.c; do
    install -D -m 0644 "$root/device/nokia/argon/memtrack/$f" "$android/device/nokia/argon/memtrack/$f"
done

build_android() (
    export JAVA_HOME="$android/prebuilts/jdk/jdk8/linux-x86"
    export PATH="$JAVA_HOME/bin:$root/toolchains/argon-python2/bin:$PATH"
    export LD_LIBRARY_PATH="$root/toolchains/argon-host-libs/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export OUT_DIR="$destination/build"
    export HOME="$destination/home"
    export ANDROID_COMPILE_WITH_JACK=false
    export LC_ALL=C
    mkdir -p -- "$destination" "$HOME"

    cd -- "$android"
    source build/envsetup.sh
    lunch "argon_go-${ARGON_BUILD_VARIANT:-userdebug}"
    m -j"${ARGON_LOS15_JOBS:-$(nproc)}" "$@"
)

staging="$destination/build/target/product/argon/system"
unset ANDROID_DUMB_APPS_DIR ANDROID_DUMB_APPS_APK_DIR
if [[ ${ARGON_KEYPAD_APPS:-1} != 0 ]]; then
    if [[ ! -d "$dumb_apps/lineageos" ]]; then
        printf 'android_dumb_apps repo not found at %s (set ANDROID_DUMB_APPS_DIR)\n' "$dumb_apps" >&2
        exit 1
    fi
    framework="$destination/build/target/common/obj/JAVA_LIBRARIES/framework_intermediates/classes.jar"
    if [[ ! -r "$framework" ]]; then
        build_android framework
    fi
    export ANDROID_DUMB_APPS_DIR="$dumb_apps"
    export ANDROID_DUMB_APPS_APK_DIR="$root/out/keypad-apks"
    if [[ ${ARGON_KEYPAD_SKIP_BUILD:-0} != 1 ]]; then
        "$dumb_apps/scripts/build-apks.sh" --framework "$framework" --out "$ANDROID_DUMB_APPS_APK_DIR"
    fi
    rm -rf -- "$staging/priv-app/SystemUI" "$staging/priv-app/TrebuchetGo" \
        "$staging/priv-app/Settings" "$staging/priv-app/PackageInstaller" \
        "$staging/priv-app/Camera2" "$staging/app/KeypadSettings" \
        "$staging/etc/default-permissions/default-permissions-contacts.xml"
else
    rm -rf -- "$staging/priv-app/KeypadSystemUI" "$staging/app/KeypadLauncher" \
        "$staging/app/KeypadSettings" "$staging/app/KeypadPhone" "$staging/app/KeypadContacts" \
        "$staging/app/KeypadMessages" "$staging/app/KeypadCalendar" "$staging/app/KeypadClock" \
        "$staging/app/KeypadCalculator"
    rm -f -- "$staging/etc/default-permissions/default-permissions-contacts.xml"
fi
# shellcheck disable=SC2086
build_android ${ARGON_LOS15_TARGETS:-bootimage systemimage recoveryimage}
