#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
dumb_apps=${ANDROID_DUMB_APPS_DIR:-"$(dirname -- "$root")/android_dumb_apps"}
framework=${ARGON_FRAMEWORK_JAR:-"$root/out/argon-los15.1/build/target/common/obj/JAVA_LIBRARIES/framework_intermediates/classes.jar"}
output=${ANDROID_DUMB_APPS_APK_DIR:-"$root/out/keypad-apks"}

exec "$dumb_apps/scripts/build-apks.sh" --framework "$framework" --out "$output" "$@"
