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
if [[ -f "$recovery_patch" ]] && ! git -C "$android/bootable/recovery" apply --reverse --check "$recovery_patch" 2>/dev/null; then
    git -C "$android/bootable/recovery" apply "$recovery_patch"
fi
webview_patch="$root/patches/los15.1/external_chromium_webview_extract_jni.patch"
if [[ -f "$webview_patch" ]] && ! git -C "$android/external/chromium-webview/patches" apply --reverse --check "$webview_patch" 2>/dev/null; then
    git -C "$android/external/chromium-webview/patches" apply "$webview_patch"
fi
endcall_patch="$root/patches/los15.1/frameworks_base_endcall_ime.patch"
if [[ -f "$endcall_patch" ]] && ! git -C "$android/frameworks/base" apply --reverse --check "$endcall_patch" 2>/dev/null; then
    git -C "$android/frameworks/base" apply "$endcall_patch"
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
for f in gpio-keys.kl matrix_keypad.kl qpnp_pon.kl; do
    install -D -m 0644 "$root/device/nokia/argon/keylayout/$f" \
        "$android/device/nokia/argon/keylayout/$f"
done
install -D -m 0644 "$root/device/nokia/argon/rootdir/init.qcom.rc" \
    "$android/device/nokia/argon/rootdir/init.qcom.rc"
install -D -m 0644 "$root/device/nokia/argon/etc/public.libraries.txt" \
    "$android/device/nokia/argon/etc/public.libraries.txt"
install -D -m 0644 "$root/device/nokia/argon/rootdir/recovery.fstab" \
    "$android/device/nokia/argon/rootdir/recovery.fstab"
if [[ -d "$root/device/nokia/argon/recovery/root" ]]; then
    mkdir -p -- "$android/device/nokia/argon/recovery/root"
    rsync -a --delete "$root/device/nokia/argon/recovery/root/" \
        "$android/device/nokia/argon/recovery/root/"
fi
install -D -m 0644 "$root/device/nokia/argon/keypad/Android.mk" "$android/device/nokia/argon/keypad/Android.mk"
rm -f -- "$android/device/nokia/argon/keypad/default-permissions-contacts.xml"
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
    lunch argon_go-userdebug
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
