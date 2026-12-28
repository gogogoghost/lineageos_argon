#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
kernel_dir="$root/kernel-4.9"
toolchain="$root/toolchains/arm-linux-androideabi-4.9/bin"
build_dir="${ARGON_KERNEL_OUT:-$root/out/argon-4.9}"

mkdir -p -- "$build_dir"
build_dir=$(cd -- "$build_dir" && pwd)
mkdir -p -- "$build_dir/arch/arm/boot/dts/qcom"

make_args=(
    -C "$kernel_dir"
    "O=$build_dir"
    ARCH=arm
    "CROSS_COMPILE=$toolchain/arm-linux-androidkernel-"
    "CC=$toolchain/real-arm-linux-androideabi-gcc"
    'HOSTCFLAGS=-O2 -Wall -fcommon'
    LOCALVERSION=
)

make "${make_args[@]}" argon_defconfig
make "${make_args[@]}" -j "${ARGON_KERNEL_JOBS:-$(nproc)}" zImage \
    dtbs modules DTSSUBDIR=qcom

modules_install="$build_dir/modules-install"
make "${make_args[@]}" modules_install INSTALL_MOD_PATH="$modules_install" INSTALL_MOD_STRIP=1

prima="$build_dir/prima"
mkdir -p "$prima"
cp -a -- "$kernel_dir/drivers/staging/prima/." "$prima/"
prima_args=(
    "M=$prima" MODNAME=wlan "WLAN_ROOT=$prima"
    CONFIG_PRONTO_WLAN=m TARGET_SUPPORTS_WEARABLES=true PANIC_ON_BUG=0
)
make "${make_args[@]}" "${prima_args[@]}" -j "${ARGON_KERNEL_JOBS:-$(nproc)}" modules
make "${make_args[@]}" "${prima_args[@]}" modules_install \
    INSTALL_MOD_PATH="$modules_install" INSTALL_MOD_STRIP=1 DEPMOD=true

kernel_release=$(cat "$build_dir/include/config/kernel.release")
mkdir -p "$build_dir/wifi-modules"
cp -- "$modules_install/lib/modules/$kernel_release/extra/wlan.ko" "$build_dir/wifi-modules/"
