# akelito
A watch, built on Zephyr and [libmaelir](https://github.com/SimonKagstrom/libmaelir).

## Setup
akelito is the west manifest repository (with the manifest in `nordic/west.yml`), so Zephyr and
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
brew install cmake ninja gperf python@3.12 ccache qemu dtc libmagic wget openocd
```

Ubuntu (24.04 or later):

```
sudo apt install --no-install-recommends git cmake ninja-build gperf ccache dfu-util \
    device-tree-compiler wget python3-dev python3-venv python3-tk xz-utils file make gcc \
    gcc-multilib g++-multilib libsdl2-dev libmagic1
```

### Workspace
In the workspace directory, with this repository cloned into `akelito/` (including the
submodules):

```
python3.12 -m venv .venv
source .venv/bin/activate
pip install west
west init -l --mf nordic/west.yml akelito
west update
west zephyr-export
west packages pip --install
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
* The board name may contain a `/`, so QEMU builds end up in `~/build/akelito/mps2/an386`
* `-d <dir>` still overrides it for a single build
* West finds the workspace by searching upwards from the current directory. To run `west build`
  from e.g. `~/build`, set `ZEPHYR_BASE` to the workspace's `zephyr/` directory

## Layout
* `src/`: platform-independent code
* `nordic/bangle_js/`: the Zephyr target for the Bangle.js 2
* `nordic/boards/espruino/bangle_js2/`: the Zephyr board definition for the watch
* `nordic/west.yml`: the west manifest
* `qt/bangle_js/` (not yet): the Qt simulator

## Building
With the venv activated, from anywhere inside the workspace directory.

### The watch
Flashed over SWD with a CMSIS-DAP probe (e.g. a Pico running debugprobe). OpenOCD is the
default runner, and pyOCD an alternative (`-r pyocd`). The console is RTT.

```
west build -b bangle_js2 akelito/nordic/bangle_js
west flash -d ~/build/akelito/bangle_js2
```

### QEMU
A Cortex-M4 like the watch, but without its hardware. Useful for checking that the code builds,
links and runs:

```
west build -b mps2/an386 akelito/nordic/bangle_js
west build -b mps2/an386 -t run akelito/nordic/bangle_js
```

Quit QEMU with `Ctrl-a x`.
