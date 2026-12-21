# Kadrio

Kadrio is a desktop media player built with a C17 engine, FFmpeg libraries, and Qt Quick. Both editions play local files with synchronized audio and video, pause and seek, and show track details. Pro conversion remains a future milestone.

## Build and run

Use CMake 3.24 or newer, Ninja, a C17/C++20 toolchain, Qt 6.8 or newer with Quick, Quick Controls, Multimedia, Concurrent, Test and Quick Test, and FFmpeg 6 or newer with development headers for avformat, avcodec, avutil, swresample and swscale.

- On macOS with Homebrew, run `brew install cmake ninja qtdeclarative qtmultimedia ffmpeg`.
- On Ubuntu, install `libavformat-dev libavcodec-dev libavutil-dev libswresample-dev libswscale-dev` alongside the Qt SDK.
- On Windows, point `FFMPEG_ROOT` at a shared desktop build containing `include/`, `lib/` and `bin/`. Add its `bin/` directory to `PATH`.

For a separate Qt SDK, set `CMAKE_PREFIX_PATH` to its desktop kit directory.

```sh
cmake --preset basic
cmake --build --preset basic
ctest --preset basic
cmake --install build/basic
```

On macOS, run `open install/basic/Kadrio.app`. On Linux and Windows, launch `Kadrio` or `Kadrio.exe` from `install/basic/bin/`. These development installs use the local Qt and FFmpeg shared libraries.

Replace `basic` with `pro` to build the separate Pro edition. Its macOS app is `install/pro/Kadrio Pro.app`. Pro currently shares the same playback features as Basic. Its conversion menu action is a placeholder.

## Try playback

Drop [the sample MP4](tests/fixtures/av.mp4) onto the window to play it. If no audio device is available, choose **Play without audio** in the message above the controls. Choose **Media → Play demo** for a 90-second animated test scene. Press **Space** to pause or resume. Drag the timeline or use the arrow keys to seek. Press **F** for fullscreen and **Escape** to exit.

Playback decodes audio to the selected device format and presents timestamped frames through Qt Multimedia. Bounded queues keep memory use predictable and paused seeks discard old output. Engine and controller tests use fake devices to check buffering, cancellation, track timing and rapid seeks. The native reader test decodes the complete MP4 into test sinks and verifies frame order and the final audio sample count. See [fixture generation](tests/fixtures/README.md) and [the implementation plan](PLAYER_DESIGN.md).

## Application icon

Edit [the vector source](packaging/icons/kadrio.svg) and run `sh packaging/icons/generate.sh` on macOS with librsvg and ImageMagick installed. The generated PNG, ICNS and ICO assets are shared by both editions.
