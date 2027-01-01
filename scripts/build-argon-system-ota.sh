#!/usr/bin/env bash
# Build an Argon system-only sideload from the locally signed full release.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
dest="$root/out/argon-los15.1"
release=${ARGON_RELEASE_OUT:-"$dest/release"}
keys=${ARGON_RELEASE_KEYS_DIR:-"$HOME/keys/lineage-argon"}
host="$dest/build/host/linux-x86"
export JAVA_HOME="$root/los15.1/prebuilts/jdk/jdk8/linux-x86"
export PATH="$JAVA_HOME/bin:$root/toolchains/argon-python2/bin:$host/bin:$PATH"
export LD_LIBRARY_PATH="$host/lib64:$root/toolchains/argon-host-libs/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
cd "$root/los15.1"
source_zip=$(realpath "$release/orangeos-argon-ota-latest-signed.zip")
output=${source_zip/orangeos-argon-ota-/orangeos-argon-system-}
[[ "$output" != "$source_zip" ]]
verify() {
    python2 build/make/tools/releasetools/check_ota_package_signature.py "$keys/releasekey.x509.pem" "$1"
}
verify "$source_zip"
work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT
simg2img "$release/system.img" "$work/system.raw"
python3 - "$source_zip" "$work" <<'PY'
from pathlib import Path
import hashlib
import sys
import zipfile

work = Path(sys.argv[2])
image = work / 'system.raw'
if image.stat().st_size != 800 * 1024**2:
    raise SystemExit('Unexpected Argon system partition size')
with zipfile.ZipFile(sys.argv[1]) as src, zipfile.ZipFile(work / 'update.zip', 'w') as out:
    if b'pre-device=argon' not in src.read('META-INF/com/android/metadata').splitlines():
        raise SystemExit('Not an Argon OTA')
    # Reuse only the signed, unconditional system transfer. Read back all written
    # ranges in recovery. Erased blocks have unspecified storage device contents.
    lines = src.read('system.transfer.list').decode('ascii').splitlines()
    if lines[0] != '4' or lines[2:4] != ['0', '0']:
        raise SystemExit('Expected full block OTA')
    ranges = []
    for line in lines[4:]:
        op, spec = line.split()
        n, *bounds = map(int, spec.split(','))
        if op not in ('new', 'zero', 'erase') or n != len(bounds) or n % 2:
            raise SystemExit('Unsupported block transfer')
        for lo, hi in zip(bounds[::2], bounds[1::2]):
            if not 0 <= lo < hi <= image.stat().st_size // 4096:
                raise SystemExit('Invalid system range')
            if op != 'erase':
                ranges.append((lo, hi))
    if sum(b - a for a, b in ranges) != int(lines[1]):
        raise SystemExit('Invalid block count')
    digest = hashlib.sha1()
    with image.open('rb') as raw:
        for lo, hi in sorted(ranges):
            raw.seek(lo * 4096)
            digest.update(raw.read((hi - lo) * 4096))
    blocks = str(len(ranges)*2) + ''.join(',%d,%d' % pair for pair in sorted(ranges))
    for name in ['META-INF/com/android/metadata', 'META-INF/com/google/android/update-binary',
                 'META-INF/org/lineageos/releasekey', 'system.new.dat.br', 'system.patch.dat',
                 'system.transfer.list', 'system/build.prop', 'file_contexts.bin']:
        out.writestr(src.getinfo(name), src.read(name))
    out.writestr('META-INF/com/google/android/updater-script', f'''assert(getprop("ro.product.device") == "argon" || abort("Expected Argon"));
ifelse(is_mounted("/system"), unmount("/system"));
assert(!is_mounted("/system"));
ui_print("Updating OrangeOS system");
show_progress(0.80, 0);
block_image_update("/dev/block/mmcblk0p29", package_extract_file("system.transfer.list"), "system.new.dat.br", "system.patch.dat") || abort("System update failed");
ui_print("Verifying system");
show_progress(0.20, 0);
assert(range_sha1("/dev/block/mmcblk0p29", "{blocks}") == "{digest.hexdigest()}" || abort("System verification failed"));
set_progress(1.0);
ui_print("System verified");
''')
PY
java -Xmx2048m -Djava.library.path="$host/lib64" -jar "$host/framework/signapk.jar" -w \
    "$keys/releasekey.x509.pem" "$keys/releasekey.pk8" "$work/update.zip" "$work/signed.zip"
verify "$work/signed.zip"
mv -- "$work/signed.zip" "$output"
sha256sum "$output"
