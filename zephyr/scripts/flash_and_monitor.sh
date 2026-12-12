#!/usr/bin/env bash
# Flashes the build, starts it and shows the RTT console. Ctrl-C ends the session and takes the
# watch out of debug mode, ready to unplug.
#   flash_and_monitor.sh [build-dir]   (default: $BUILD_DIR, the current
#                                      directory if it is a build directory, or
#                                      ~/build/akelito/bangle_js2)
#   flash_and_monitor.sh -n            monitor only, without flashing or resetting
set -euo pipefail

SCRIPT_DIR=$(dirname "$(readlink -f "$0")")
source "$SCRIPT_DIR/openocd_common.sh"

FLASH_CMDS=()
if [[ "${1:-}" == "-n" ]]; then
    shift
else
    HEX=${1:-$BUILD_DIR}/zephyr/zephyr.hex
    [[ -f "$HEX" ]] || { echo "No $HEX: build first" >&2; exit 1; }
    # Give the firmware time to set up its RTT control block before searching for it
    FLASH_CMDS=(-c "program {$HEX} verify reset" -c "sleep 500")
fi

LOG=$(mktemp --tmpdir akelito-openocd.XXXXXX.log)
OPENOCD_PID=

cleanup()
{
    trap - EXIT INT TERM
    if [[ -n "$OPENOCD_PID" ]]; then
        kill "$OPENOCD_PID" 2> /dev/null || true
        wait "$OPENOCD_PID" 2> /dev/null || true
    fi
    echo
    "$SCRIPT_DIR/detach.sh" 2>&1 | grep -e "akelito:" -e "Error" || true
    rm -f "$LOG"
}
trap cleanup EXIT INT TERM

# The whole RAM is searched, so no symbol lookup is needed
"$OPENOCD" "${OPENOCD_SETUP[@]}" \
    -c init \
    "${FLASH_CMDS[@]}" \
    -c "rtt setup 0x20000000 0x40000 {SEGGER RTT}" \
    -c "rtt start" \
    -c "rtt server start $RTT_PORT 0" \
    > "$LOG" 2>&1 &
OPENOCD_PID=$!

# Flashing takes a while
for _ in $(seq 100); do
    grep -q "Listening on port $RTT_PORT" "$LOG" && break
    if ! kill -0 "$OPENOCD_PID" 2> /dev/null; then
        cat "$LOG" >&2
        OPENOCD_PID=
        exit 1
    fi
    sleep 0.3
done
grep -q "Listening on port $RTT_PORT" "$LOG" || { cat "$LOG" >&2; exit 1; }
grep -q "Control block found" "$LOG" || echo "Warning: no RTT control block found" >&2

nc localhost "$RTT_PORT" || true
