#!/usr/bin/env bash
# Flashes the build, starts it and leaves the watch out of debug mode, ready to unplug.
#   flash_and_detach.sh [build-dir]    (default: $BUILD_DIR, the current
#                                      directory if it is a build directory, or
#                                      ~/build/akelito/bangle_js2)
set -euo pipefail

source "$(dirname "$(readlink -f "$0")")/openocd_common.sh"

HEX=${1:-$BUILD_DIR}/zephyr/zephyr.hex
[[ -f "$HEX" ]] || { echo "No $HEX: build first" >&2; exit 1; }

exec "$OPENOCD" "${OPENOCD_SETUP[@]}" \
    -c "$OPENOCD_DETACH_PROC" \
    -c init \
    -c "program {$HEX} verify reset" \
    -c akelito_detach \
    -c shutdown
