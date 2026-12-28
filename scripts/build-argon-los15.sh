#!/usr/bin/env bash
set -eo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
android="$root/los15.1"
destination="$root/out/argon-los15.1"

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
m -j"${ARGON_LOS15_JOBS:-$(nproc)}" bootimage systemimage
