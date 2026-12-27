# Shared by the flash/detach/monitor scripts: OpenOCD setup for the Bangle.js 2 on a CMSIS-DAP
# probe (the Pico debugprobe). Sourced, not run.
#
# Environment overrides:
#   OPENOCD    the OpenOCD binary (default: openocd from PATH, i.e. the activated Zephyr venv)
#   BUILD_DIR  the Zephyr build directory (default: the current directory if it is one, else
#              ~/build/akelito/bangle_js2)

OPENOCD=${OPENOCD:-openocd}
if [[ -z "${BUILD_DIR:-}" ]]; then
    if [[ -f zephyr/zephyr.hex || -f merged_bangle_js2_nrf52840.hex ]]; then
        BUILD_DIR=$PWD
    else
        BUILD_DIR=$HOME/build/akelito/bangle_js2
    fi
fi
RTT_PORT=${RTT_PORT:-5555}

# Prints the file to flash: MCUboot and the application for a --sysbuild build, else only the
# application, which then runs without MCUboot
find_hex()
{
    local hex

    for hex in "$1/merged_bangle_js2_nrf52840.hex" "$1/zephyr/zephyr.hex"; do
        if [[ -f "$hex" ]]; then
            echo "$hex"
            return
        fi
    done
    echo "Nothing to flash in $1: build first" >&2
    return 1
}

if ! command -v "$OPENOCD" > /dev/null; then
    echo "OpenOCD not found: activate the Zephyr venv, or set OPENOCD" >&2
    exit 1
fi

# The Zephyr SDK's OpenOCD is older, and has target/nrf52.cfg rather than target/nordic/nrf52.cfg
OPENOCD_SETUP=(
    -c "set WORKAREASIZE 0x4000"
    -f interface/cmsis-dap.cfg
    -c "transport select swd"
    -f target/nrf52.cfg
)

# Leaves the nRF52 as if no debugger had been attached, so that it sleeps at its normal current.
# A pin or soft reset clears none of this, only a power-on reset does, and the watch's battery
# can't be removed:
# - DHCSR.C_DEBUGEN (halting debug) and DEMCR.TRCENA (DWT/ITM) are set by OpenOCD on attach. The
#   firmware can't clear C_DEBUGEN itself; the clock screen shows a D while it's set
# - CDBGPWRUPREQ/CSYSPWRUPREQ in the DP's CTRL/STAT keep the chip in Debug Interface mode, with
#   the debug power domain and clocks on. They are latched in the DP, so pulling the cable
#   doesn't clear them
OPENOCD_DETACH_PROC='
proc akelito_detach {} {
    poll
    # Clearing C_DEBUGEN while halted is UNPREDICTABLE
    if {[nrf52.cpu curstate] eq "halted"} {
        resume
    }
    # From here on, OpenOCD must not touch the core, or it re-enables debug
    poll off
    # DEMCR: no vector catch, TRCENA off
    mww 0xE000EDFC 0
    # DHCSR: the key, and C_DEBUGEN off
    mww 0xE000EDF0 0xA05F0000
    # DP CTRL/STAT: drop the power-up requests, then check the acks (bits 29 and 31) went low
    nrf52.dap dpreg 4 0
    set ctrl_stat [nrf52.dap dpreg 4]
    if {$ctrl_stat & 0xa0000000} {
        echo "akelito: the debug domain is still powered (CTRL/STAT $ctrl_stat)"
    } else {
        echo "akelito: detached, out of debug mode"
    }
}
'
