# Repository Guidelines

Kadrio is in the design phase. Start with [PLAYER_DESIGN.md](PLAYER_DESIGN.md) for the architecture, implementation order, and acceptance tests. The repository has no source tree, build configuration, or runnable application yet.

## Planned Project Structure

- `include/media/` defines the public C API. Keep Qt and FFmpeg types out of these headers.
- `engine/core/` owns sessions, clocks, and queues. Put demuxing, decoding, and format conversion in `engine/ffmpeg/`.
- `desktop/qt/` holds controllers and device adapters. Put Qt Quick views in `desktop/qml/` and wire services together in `app/`.
- `features/convert/` contains the Pro queue, profiles, and bundled FFmpeg runner. Basic must build with this directory absent.
- Keep fixtures and fake devices in `tests/` and package manifests in `packaging/`.

## Build and Development

For documentation changes, run `git diff --cached --check` after staging to catch whitespace errors.

Once the CMake presets exist, use separate build directories for each edition. To configure, build, and test Basic, run the following commands.

```sh
cmake --preset basic -B build/basic
cmake --build build/basic
ctest --test-dir build/basic --output-on-failure
```

For Kadrio Pro, replace `basic` with `pro` throughout.

## Coding Style and Naming

Use C17 for `libkadrio` and C++20 with Qt 6.8 or newer for the desktop app. No formatter or linter is configured. For new files, prefer four-space indentation, `snake_case` for C functions, `PascalCase` for Qt classes and QML components, and `lowerCamelCase` for Qt methods and properties.

## Testing Guidelines

Use CTest for the engine, Qt Test for controllers, and Qt Quick Test for UI interactions. Name tests after observable behavior, such as `test_pausedSeekStaysSilent`. Use deterministic clocks, fake sinks, and generated or redistributable media. Cover the relevant milestones in section 6 of the plan. No coverage percentage is defined.

## Commits and Pull Requests

There is no commit history yet. Prefer a short imperative subject such as `Discard stale frames after seeking`. In pull requests, describe the behavior change, identify affected editions, and list checks run. Link related issues and include screenshots for visible UI changes.
