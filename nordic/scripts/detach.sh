#!/usr/bin/env bash
# Takes the watch out of debug mode without flashing it, e.g. after a west debug/rtt session.
# Run it with the probe still connected, then unplug the cable
set -euo pipefail

source "$(dirname "$(readlink -f "$0")")/openocd_common.sh"

exec "$OPENOCD" "${OPENOCD_SETUP[@]}" \
    -c "$OPENOCD_DETACH_PROC" \
    -c init \
    -c akelito_detach \
    -c shutdown
