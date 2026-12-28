# akelito
A watch, built on Zephyr, [libmaelir](https://github.com/SimonKagstrom/libmaelir) and lvgl. It's for
the [bangle.js 2 watch](https://banglejs.com/), with a growing set of features.

<p align="center">
  <a href="doc/bangle_js.jpg"><img src="doc/bangle_js.jpg" alt="how it looks on the arm" width="20%"></a>
  <a href="doc/clock_screen.png"><img src="doc/clock_screen.png" alt="The clock face"></a>
  <a href="doc/calendar_screen.png"><img src="doc/calendar_screen.png" alt="The calendar"></a>
</p>
<p align="center">
  <a href="doc/gps_screen.png"><img src="doc/gps_screen.png" alt="gps screen"></a>
  <a href="doc/settings_screen.png"><img src="doc/settings_screen.png" alt="settings screen"></a>
  <a href="doc/message_screen.png"><img src="doc/message_screen.png" alt="A message"></a>
</p>
<p align="center">
  <a href="doc/incoming_call.png"><img src="doc/incoming_call.png" alt="Someone is calling"></a>
  <a href="doc/amiga_drag.png"><img src="doc/amiga_drag.png" alt="Someone is calling"></a>
  <a href="doc/clock_screen_navigation.png"><img src="doc/clock_screen_navigation.png" alt="clock screen with navigation on"></a>
</p>

* Night mode to preserve battery while unused
* Time, ticking up every minute
* Weather and step count
* Message and incoming call screens
* Calendar events, both on the clock face and as a separate screen
* GPS-logged workouts
* Find the phone from the watch, and the watch from the phone
* On-screen navigation icons with haptic feedback (for walking mainly)
* Smooth-scrolling text
* Amiga-style screen dragging to switch between screens (!)

## Setup
MacOS:

```
brew install cmake ninja gperf python@3.12 ccache dtc libmagic wget openocd node qt
```

Ubuntu (24.04 or later):

```
sudo apt install --no-install-recommends git cmake ninja-build gperf ccache dfu-util \
    device-tree-compiler wget python3-dev python3-venv python3-tk xz-utils file make gcc \
    gcc-multilib g++-multilib libsdl2-dev libmagic1 npm qt6-base-dev
```

akelito is the west manifest repository, so Zephyr and its modules are checked out next to it.
Clone it (with submodules) into a directory of its own, and in that directory:

```
python3.12 -m venv .venv
source .venv/bin/activate
pip install west
west init -l --mf zephyr/west.yml akelito
west update
west zephyr-export
west packages pip --install
west sdk install --gnu-toolchains arm-zephyr-eabi

pip install jinja2 pyyaml fonttools
npm i lv_font_conv -g
```

## Build (target)
With the venv activated, from the workspace directory:

```
west build --sysbuild -b bangle_js2 -d ~/build/akelito/bangle_js2 akelito/zephyr/bangle_js
```

`--sysbuild` also builds MCUboot. Switching to a build without it needs a pristine build (`-p`).

Flash over SWD with a CMSIS-DAP probe (e.g. a Pico running debugprobe), with the scripts in
`zephyr/scripts/`:

* `flash_and_detach.sh [build-dir]`: flash, start, and leave debug mode
* `flash_and_monitor.sh [build-dir]`: flash, start, and show the RTT console. Ctrl-C leaves debug
  mode. `-n` monitors without flashing. Draws more power than detaching
* `detach.sh`: only leave debug mode, e.g. after `west debug` or `west rtt`

Hold the button for 10 seconds to reset the watch. With MCUboot, there's also a 15 minute watchdog,
which runs while halted in a debugger as well.

### Update over Bluetooth
This needs a watch which already has MCUboot. Install [smpmgr](https://pypi.org/project/smpmgr/),
press the update button in the menu on the watch, and upload:

```
smpmgr --ble "Bangle.js akelito" --timeout 30 upgrade <build-dir>/bangle_js/zephyr/zephyr.signed.bin
```

The phone can stay connected meanwhile. The watch resets after the upload, and starts the new image,
which gets rolled back if the phone doesn't connect or if it hangs.

## Build (qt/unittest)
With the venv activated:

```
cmake -GNinja -B akelito_qt <path>/akelito/qt
cmake --build akelito_qt
```

or

```
cmake -GNinja -B akelito_unittest <path>/akelito/test/unittest
cmake --build akelito_unittest
```
