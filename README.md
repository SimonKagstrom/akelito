# akelito
A watch, built on Zephyr, [libmaelir](https://github.com/SimonKagstrom/libmaelir) and lvgl. It's for
the [bangle.js 2 watch](https://banglejs.com/), with a growing set of features.

<p align="center">
  <a href="doc/bangle_js.jpg"><img src="doc/bangle_js.jpg" alt="how it looks on the arm" width="20%"></a>
  <a href="doc/clock_screen.png"><img src="doc/clock_screen.png" alt="The clock face"></a>
  <a href="doc/calendar_screen.png"><img src="doc/calendar_screen.png" alt="The calendar"></a>
</p>
<p align="center">
  <a href="doc/message_screen.png"><img src="doc/message_screen.png" alt="A message"></a>
  <a href="doc/incoming_call.png"><img src="doc/incoming_call.png" alt="Someone is calling"></a>
  <a href="doc/amiga_drag.png"><img src="doc/amiga_drag.png" alt="Someone is calling"></a>
</p>
<p align="center">
  <a href="doc/gps_screen.png"><img src="doc/gps_screen.png" alt="gps screen"></a>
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
akelito is the west manifest repository (with the manifest in `zephyr/west.yml`), so Zephyr and
its modules are checked out next to it. West always uses the directory containing akelito as the
workspace, so clone it into a directory of its own, e.g.:

```
akelito-ws/
├── .venv/
├── akelito/      # this repository
├── modules/
└── zephyr/
```

### Host dependencies
macOS (Apple silicon):

```
brew install cmake ninja gperf python@3.12 ccache dtc libmagic wget openocd node
```

Ubuntu (24.04 or later):

```
sudo apt install --no-install-recommends git cmake ninja-build gperf ccache dfu-util \
    device-tree-compiler wget python3-dev python3-venv python3-tk xz-utils file make gcc \
    gcc-multilib g++-multilib libsdl2-dev libmagic1 npm
```

Then, for libmaelir's font conversion (see
[external/libmaelir/README.md](external/libmaelir/README.md#dependencies)):

```
npm i lv_font_conv -g
```

### Workspace
In the workspace directory, with this repository cloned into `akelito/` (including the
submodules):

```
python3.12 -m venv .venv
source .venv/bin/activate
pip install west
west init -l --mf zephyr/west.yml akelito
west update
west zephyr-export
west packages pip --install
# libmaelir's code generators and icon fonts
pip install jinja2 pyyaml fonttools
west sdk install --gnu-toolchains arm-zephyr-eabi
```

The SDK is installed in the home directory, and is shared between workspaces.

### Out-of-tree builds
By default, `west build` puts the build directory in `build/` under the current directory. To
keep the builds out of the source tree, set the build directory format for the workspace:

```
west config build.dir-fmt ~/build/akelito/{board}
```

* Leave the path unquoted, so that the shell expands `~`
* This is stored in the workspace's `.west/config`, so it doesn't affect other workspaces
* `-d <dir>` still overrides it for a single build
* West finds the workspace by searching upwards from the current directory. To run `west build`
  from e.g. `~/build`, set `ZEPHYR_BASE` to the workspace's `zephyr/` directory

## Layout
* `src/`: platform-independent code
* `zephyr/bangle_js/`: the Zephyr target for the Bangle.js 2 (`sysbuild/` is for MCUboot)
* `zephyr/boards/espruino/bangle_js2/`: the Zephyr board definition for the watch
* `zephyr/west.yml`: the west manifest
* `qt/bangle_js/` (not yet): the Qt simulator

## Building
With the venv activated, from anywhere inside the workspace directory.

### The watch
Flashed over SWD with a CMSIS-DAP probe (e.g. a Pico running debugprobe). OpenOCD is the
default runner, and pyOCD an alternative (`-r pyocd`). The console is RTT.

```
west build --sysbuild -b bangle_js2 akelito/zephyr/bangle_js
west flash -d ~/build/akelito/bangle_js2
```

`--sysbuild` also builds MCUboot, which starts the application. Without it, the application is
built to run on its own, and overwrites MCUboot when flashed. Switching between the two needs a
pristine build (`-p`). The flash layout is in `zephyr/bangle_js/partitions.dtsi`.

Once a debugger has been attached, the nRF52 stays in debug mode and draws more current, even
after the cable is pulled. Only a power-on reset clears that, and the battery can't be removed.
The scripts in `zephyr/scripts/` (OpenOCD from the venv; the build directory defaults to the
current directory if it is one, else `~/build/akelito/bangle_js2`) leave the watch out of debug
mode:

* `flash_and_detach.sh [build-dir]`: flash, start, and leave debug mode
* `flash_and_monitor.sh [build-dir]`: flash, start, and show the RTT console. Ctrl-C leaves debug
  mode. `-n` monitors without flashing
* `detach.sh`: only leave debug mode, e.g. after `west debug` or `west rtt`
