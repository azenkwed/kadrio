# Repository Guidelines

Start with [PLAYER_DESIGN.md](PLAYER_DESIGN.md) for the architecture, implementation order, and acceptance tests.

## Project Structure

- `include/media/` defines the public C API. Keep Qt and FFmpeg types out of these headers.
- `engine/core/` owns sessions, clocks, and queues. Put demuxing, decoding, and format conversion in `engine/ffmpeg/`.
- `desktop/qt/` holds controllers and device adapters. Put Qt Quick views in `desktop/qml/` and wire services together in `app/`.
- `features/convert/` contains the Pro queue, profiles, and bundled FFmpeg runner. Basic must build with this directory absent.
- Keep fixtures and fake devices in `tests/` and package manifests in `packaging/`.

## Build and Development

For documentation changes, run `git diff --cached --check` after staging to catch whitespace errors.

Use separate build directories for each edition. To configure, build, and test Basic, run the following commands.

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

Complete requested points one at a time. For each point that changes repository files, run the relevant local tests and checks, make a separate commit and push the current branch to its remote without waiting for a reminder. Leave unrelated user changes untouched.

After each push, monitor GitHub Actions for the exact pushed commit. Wait for the workflows to finish and verify that all required builds and tests passed, including Basic and Pro on Windows, macOS and Linux. Do not start the next point or report completion while checks are pending, cancelled, missing or failing. Investigate failures, fix them, retest locally, push the correction and verify the new commit. If blocked, report the blocker and link the run. Include the verified commit and Actions result in the completion report.

Use `feat: Add a sleep timer` or `feat(player): Add a sleep timer` for a new user-facing feature. Use `fix: Discard stale frames after seeking` for fixes and `docs:`, `test:` or `chore:` for maintenance. Preserve the feature prefix when squashing. A push to main containing a feature advances the minor version once and resets the patch to zero. Other pushes advance the patch. In pull requests, describe the behavior change, identify affected editions, and list checks run. Link related issues and include screenshots for visible UI changes.
