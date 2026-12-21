# Kadrio

Kadrio is a desktop media player built with a C17 engine and a Qt Quick interface. This first milestone runs a **silent, simulated 90-second timeline** in both Kadrio and Kadrio Pro. Opening a local file adds its name to the playlist and starts the same simulation. Media decoding and Pro conversion are still planned.

## Build and run

Use CMake 3.24 or newer, Ninja, a C17/C++20 toolchain, and Qt 6.8 or newer with Qt Quick, Quick Controls, Qt Test, and Qt Quick Test. On macOS with Homebrew, install the build dependencies with `brew install cmake ninja qtdeclarative`. For a separate Qt SDK, set `CMAKE_PREFIX_PATH` to its desktop kit directory.

```sh
cmake --preset basic
cmake --build --preset basic
ctest --preset basic
cmake --install build/basic
```

On macOS, run `open install/basic/Kadrio.app`. On Linux and Windows, launch `Kadrio` or `Kadrio.exe` from `install/basic/bin/`. These development installs use the local Qt runtime.

Replace `basic` with `pro` in the commands to build the separate Pro edition. Its macOS app is `install/pro/Kadrio Pro.app`. Only Pro includes the disabled **Media → Convert** menu item.

## Try the player

Choose **Play demo** or drop local files onto the window. Press **Space** to pause, drag the timeline to move the sun, then resume. The left and right arrows seek five seconds. Press **F** for fullscreen and **Escape** to exit. Open the playlist to switch items. Stop keeps the current item selected and resets its position.

See [the implementation plan](PLAYER_DESIGN.md) for the next milestone and acceptance tests.
