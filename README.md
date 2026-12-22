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

## Download a build

Open [Desktop in GitHub Actions](https://github.com/azenkwed/kadrio/actions/workflows/desktop.yml) and select a successful push to `main` or a manual run. Under **Artifacts**, choose the edition and operating system. Extract the downloaded artifact and the archive inside it. Keep the application and its runtime files together.

- On Windows, launch the executable in the extracted ZIP.
- On Linux, run the executable under `bin/` in the extracted tarball. Builds target Ubuntu 24.04 and still use system libraries for graphics, audio and codec dependencies.
- On macOS, open the app in the extracted tarball. Development bundles use an ad hoc signature and are not notarized.

Version tags beginning with `v` publish all six archives to a GitHub release after the build matrix succeeds.

## Try playback

Drop [the sample MP4](tests/fixtures/av.mp4) onto the window to play it. If no audio device is available, choose **Play without audio** in the message above the controls. Choose **Media → Play demo** for a 90-second animated test scene. Press **Space** to pause or resume. Drag the timeline or use the arrow keys to seek. Press **F** for fullscreen and **Escape** to exit.

Choose **Audio → Audio track** to change languages while playing or paused. Try [the two-track clip](tests/fixtures/tracks.mp4) to switch between a tone and silence. The player preserves the current position. It also handles quarter-turn rotation, non-square pixels and variable frame durations.

Open **View → File details** to inspect the file size, duration, format and tracks. The dialog marks the selected video and audio tracks. Press **Ctrl+I** on Windows or Linux, or **Command+I** on macOS.

Use **Media → Add files** to queue files without interrupting playback. Open **View → Playlist** and use the menu beside any item to move or remove it. With the list focused, use **Up** and **Down** to browse, **Enter** to play, **Alt+Up** or **Alt+Down** to reorder, and **Delete** or **Backspace** to remove an entry. If a file fails to open, choose **Retry** or **Skip** to continue to the next item.

Playback decodes audio to the selected device format and presents timestamped frames through Qt Multimedia. Bounded queues keep memory use predictable and paused seeks discard old output. Engine and controller tests use fake devices to check buffering, cancellation, track timing and rapid seeks. The native reader test decodes the complete MP4 into test sinks and verifies frame order and the final audio sample count. See [fixture generation](tests/fixtures/README.md) and [the implementation plan](PLAYER_DESIGN.md).

## Application icon

Edit [the vector source](packaging/icons/kadrio.svg) and run `sh packaging/icons/generate.sh` on macOS with librsvg and ImageMagick installed. The generated PNG, ICNS and ICO assets are shared by both editions.
