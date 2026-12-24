# Build and contribute

Kadrio uses C17 for the media library and C++20 with Qt 6.8 or newer for the desktop application. The Basic and Pro editions use separate CMake presets.

## Build and test

```sh
cmake --preset basic -B build/basic
cmake --build build/basic
ctest --test-dir build/basic --output-on-failure
```

Replace `basic` with `pro` to build and test Kadrio Pro. Pro requires a bundled FFmpeg executable with the encoders and muxers used by its export profiles.

## Project map

- `include/media/` contains the public C API.
- `engine/core/` contains sessions, clocks and queues.
- `engine/ffmpeg/` contains demuxing, decoding and format conversion.
- `desktop/qt/` contains controllers and device adapters.
- `desktop/qml/` contains the Qt Quick interface.
- `features/convert/` contains Pro export profiles and the conversion queue.
- `tests/` contains engine, UI and media fixtures.

See [PLAYER_DESIGN.md](https://github.com/azenkwed/kadrio/blob/main/PLAYER_DESIGN.md) for architecture and acceptance tests. Run relevant CTest targets after changes. Keep generated build outputs out of commits.
