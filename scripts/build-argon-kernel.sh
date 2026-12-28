#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
kernel_dir="$root/kernel-3.18"
toolchain="$root/toolchains/arm-linux-androideabi-4.9/bin"
build_dir="${ARGON_KERNEL_OUT:-$root/out/argon-3.18}"

mkdir -p -- "$build_dir"
build_dir=$(cd -- "$build_dir" && pwd)
mkdir -p -- "$build_dir/arch/arm/boot/dts/qcom"

# Use the GCC binary directly because the period AOSP wrapper needs /usr/bin/python.
# Older DTC requires -fcommon to link correctly with modern host GCC.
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
    qcom/msm8905-nokia-argon.dtb
