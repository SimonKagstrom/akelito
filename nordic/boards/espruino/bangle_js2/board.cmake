# A CMSIS-DAP probe (the Pico debugprobe) on the SWD pads. OpenOCD is the default runner,
# pyOCD is an alternative (west flash -r pyocd)
set(OPENOCD_NRF5_SUBFAMILY nrf52)
set(OPENOCD_NRF5_INTERFACE cmsis-dap)
board_runner_args(pyocd "--target=nrf52840" "--frequency=4000000")

include(${ZEPHYR_BASE}/boards/common/openocd-nrf5.board.cmake)
include(${ZEPHYR_BASE}/boards/common/pyocd.board.cmake)
