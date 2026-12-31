#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
android="$root/los15.1"
destination="$root/out/argon-los15.1"
out_dir="$destination/build"
host_out="$out_dir/host/linux-x86"
keys_dir="${ARGON_RELEASE_KEYS_DIR:-$HOME/keys/lineage-argon}"
release_dir="${ARGON_RELEASE_OUT:-$destination/release}"
stamp="${ARGON_RELEASE_STAMP:-$(date +%Y%m%d-%H%M)}"

for key in releasekey platform shared media; do
    if [[ ! -r "$keys_dir/${key}.pk8" || ! -r "$keys_dir/${key}.x509.pem" ]]; then
        printf 'Missing signing key %s/{%s.pk8,%s.x509.pem}\n' "$keys_dir" "$key" "$key" >&2
        exit 1
    fi
done

if [[ ${ARGON_SKIP_BUILD:-0} != 1 ]]; then
    variant="${ARGON_BUILD_VARIANT:-user}"
    prod_out="$out_dir/target/product/argon"
    cur_type=$(grep -m1 '^ro\.build\.type=' "$prod_out/system/build.prop" 2>/dev/null | cut -d= -f2 || true)
    if [[ -n "$cur_type" && "$cur_type" != "$variant" ]]; then
        echo "==> Cleaning staging directories for build variant switch ($cur_type -> $variant)"
        rm -rf -- "$prod_out/system" "$prod_out/root" "$prod_out/recovery" \
            "$prod_out/obj/PACKAGING/target_files_intermediates" \
            "$prod_out/obj/EXECUTABLES/adbd_intermediates" \
            "$prod_out/obj/ETC/system_build_prop_intermediates" \
            "$prod_out/system.img" "$prod_out/boot.img" "$prod_out/recovery.img"
    fi
    ARGON_BUILD_VARIANT="$variant" \
    ARGON_LOS15_TARGETS="target-files-package otatools bro" \
        "$root/scripts/build-argon-los15.sh"
fi

tf_dir="$out_dir/target/product/argon/obj/PACKAGING/target_files_intermediates"
unsigned_tf=$(ls -t "$tf_dir"/argon_go-target_files-*.zip 2>/dev/null | head -n 1 || true)
if [[ -z "$unsigned_tf" || ! -f "$unsigned_tf" ]]; then
    printf 'Unsigned target-files zip not found in %s\n' "$tf_dir" >&2
    exit 1
fi

mkdir -p -- "$release_dir"
signed_tf="$release_dir/argon_go-target_files-${stamp}-signed.zip"
ota_zip="$release_dir/orangeos-argon-ota-${stamp}-signed.zip"
img_zip="$release_dir/orangeos-argon-img-${stamp}-signed.zip"

export JAVA_HOME="$android/prebuilts/jdk/jdk8/linux-x86"
export PATH="$JAVA_HOME/bin:$root/toolchains/argon-python2/bin:$host_out/bin:$PATH"
export LD_LIBRARY_PATH="$host_out/lib64:$root/toolchains/argon-host-libs/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LC_ALL=C

cd -- "$android"

echo "==> Signing target-files with keys from $keys_dir"
python2 build/make/tools/releasetools/sign_target_files_apks \
    -p "$host_out" \
    -o \
    -d "$keys_dir" \
    "$unsigned_tf" \
    "$signed_tf"

echo "==> Building signed recovery OTA zip"
python2 build/make/tools/releasetools/ota_from_target_files \
    -p "$host_out" \
    -v \
    -k "$keys_dir/releasekey" \
    --block \
    "$signed_tf" \
    "$ota_zip"

echo "==> Building signed fastboot image zip & extracting images"
python2 build/make/tools/releasetools/img_from_target_files \
    "$signed_tf" \
    "$img_zip"

unzip -o -j "$signed_tf" \
    IMAGES/boot.img IMAGES/recovery.img IMAGES/system.img \
    -d "$release_dir"

echo "==> Verifying target-files and OTA zip signatures"
python2 build/make/tools/releasetools/check_target_files_signatures \
    "$signed_tf"
python2 build/make/tools/releasetools/check_ota_package_signature.py \
    "$keys_dir/releasekey.x509.pem" \
    "$ota_zip"

ln -sfn "$(basename -- "$ota_zip")" "$release_dir/orangeos-argon-ota-latest-signed.zip"
ln -sfn "$(basename -- "$signed_tf")" "$release_dir/argon_go-target_files-latest-signed.zip"
ln -sfn "$(basename -- "$img_zip")" "$release_dir/orangeos-argon-img-latest-signed.zip"

echo
echo "Production release artifacts ready in $release_dir:"
ls -lh "$release_dir/boot.img" "$release_dir/recovery.img" "$release_dir/system.img" \
    "$ota_zip" "$img_zip" "$signed_tf"
