# Playback and conversion qualification

## Pro conversion checks for v0.5.0

The [desktop workflow for 8cfde96](https://github.com/azenkwed/kadrio/actions/runs/52829212896) passed all 13 jobs on 30 December 2026. The Pro jobs ran [the converter suite](tests/test_converter.cpp) before installation and again after deployment with the absolute path of the packaged FFmpeg executable. The following times are for the second run. They include the tests with simulated failures.

| Runner | Packaged encoder suite | Result |
| --- | ---: | --- |
| Windows | 27.66 s | Passed |
| macOS | 31.61 s | Passed |
| Ubuntu 24.04 | 20.41 s | Passed |

### Checks and evidence

- [Export profiles](https://github.com/azenkwed/kadrio/actions/runs/52813955725). Read the published WebM, MP4, MKV, MP3, GIF and MP4 clip outputs through the decoder. Check SRT text including accented characters and decode the SUP bitmap at its expected size and position.
- [Folder batch](https://github.com/azenkwed/kadrio/actions/runs/52816181735). Create 50 videos in reverse order and check every output name, queue position, frame count and audio presence.
- [Recovery](https://github.com/azenkwed/kadrio/actions/runs/52818245971). Exit a separate process without running destructors at 50% simulated progress. Check that the partial file is removed, the interrupted job runs first, and a second restart finds both outputs completed.
- [Cancellation and retry](https://github.com/azenkwed/kadrio/actions/runs/52820403089). Cancel during encoding or select an invalid track. Retry, retain the waiting job and verify both outputs once in order.
- [Storage failures](https://github.com/azenkwed/kadrio/actions/runs/52822536102). Simulate an encoder reporting a full disk, remove a source or destination directory, and create a conflicting file during verification. Check that Save as can publish the verified result elsewhere.
- [Timing](https://github.com/azenkwed/kadrio/actions/runs/52824893541). Compare audio start and end offsets relative to video in WebM, MP4 and MKV within 50 ms. Check SRT cue boundaries and SUP display and clear times separately.
- [Picture integrity](https://github.com/azenkwed/kadrio/actions/runs/52826680065). Compare dimensions, all 32 frames and duration within 50 ms. Require identical decoded pixels for MKV stream copy and mean absolute RGB error below 12 per frame on an 8-bit scale for MP4 and WebM.

These checks use short local fixtures. The picture threshold applies only to the test pattern. The storage test uses a simulated disk-full response. Physical storage exhaustion, long-running conversions, playback during an encoder crash and clean-machine installation remain release qualification work.

## v0.3.0 local regression checks, 29 December 2026

The [desktop workflow at d22958c](https://github.com/azenkwed/kadrio/actions/runs/52619019629) passed for Basic and Pro on Windows, Ubuntu and macOS. The [controller tests](tests/test_controller.cpp) and [Qt Quick tests](tests/qml/tst_Player.qml) cover these cases.

- A single player advances through 24 copies of a synthetic H.264/AAC clip. A simulated audio device consumes the submitted PCM. Each item must deliver its first and last frame in order before the playlist ends. This accelerates transitions. Sustained hardware playback still needs measurement.
- Eight switches alternate H.264/MP4 and HEVC/MKV. Three paused seeks must land on the frame starting at 720 ms for a 735 ms target without writing audio. After resume, switching during another seek must clear pending audio and video. The test checks frame dimensions against the selected item.
- The Windows development builds each passed five repetitions of four folder controller tests and one UI test. They cover edits during a nested 1,000-file import, cancellation, clearing pending batches, a second import while playing and the progress controls.
- The [loopback tests](tests/network_playback.py) passed HTTP retry, dropped connections, timeout, cancellation and HLS recovery on all six builds. DASH retry, missing fragments and cancellation passed in both editions on Windows and Ubuntu. Both macOS jobs skipped DASH because the linked FFmpeg lacked the demuxer. Confirm package support and sustained live playback during v0.9.0 qualification.

## Local compatibility milestone, 29 December 2026

[Desktop run 52603030313](https://github.com/azenkwed/kadrio/actions/runs/52603030313) built [v0.2.30](https://github.com/azenkwed/kadrio/releases/tag/v0.2.30) from `e5e7c28`. Each installed player passed all 27 cases before archiving. Each job reported the same 19 local demuxer families, no missing aliases and the same FFmpeg executable hash as its [v0.2.28 baseline](FFPLAY_PARITY.md#020-local-playback-qualification).

| Platform | Basic | Pro |
| --- | --- | --- |
| Windows | [27/27](https://github.com/azenkwed/kadrio/actions/runs/52603030313/job/162773721963) | [27/27](https://github.com/azenkwed/kadrio/actions/runs/52603030313/job/162773721735) |
| macOS | [27/27](https://github.com/azenkwed/kadrio/actions/runs/52603030313/job/162773721881) | [27/27](https://github.com/azenkwed/kadrio/actions/runs/52603030313/job/162773721888) |
| Ubuntu 24.04 | [27/27](https://github.com/azenkwed/kadrio/actions/runs/52603030313/job/162773721782) | [27/27](https://github.com/azenkwed/kadrio/actions/runs/52603030313/job/162773721812) |

The [installed-player suite](scripts/check_playback.py) checked 12 video inputs, 13 audio-only inputs and two expected errors. The angle changed to 64 × 48 and the selected audio language changed to DEU in separate fixtures. Both continued playing. File details showed six channels for AC-3 and eight for FLAC. The player rejected corrupt MP4 and local FFconcat input.

The Windows development builds passed the same 27 cases each, CTest (Basic 9/9, Pro 11/11) and seven Python tests. The installed checks use software Qt Quick rendering and allow silent decoding when a device is unavailable. Physical A/V timing and speaker routing are scheduled for v0.9.0.

## Installed packages, 27 December 2026

[Desktop run 52146155492](https://github.com/azenkwed/kadrio/actions/runs/52146155492) at `8d2758b` passed the installed GUI checks on Windows and macOS in both editions. macOS Basic reported VideoToolbox on HD H.264 and software decoding on FFV1. Linux found all 19 demuxer families but failed to load the Qt Quick Basic style at startup. The packaging fix collects dependencies from the deployed plugins and sets relative library paths.

## Windows development run

### Package playback checks, 27 December 2026

Windows x64, Qt 6.8.3, MSVC 19.42, Debug. The FFmpeg SDK manifest matched all 19 reader demuxer families including GIF, with no missing aliases. Six Python tests passed. The new GUI check exercises five video inputs and requires rejection of a corrupt MP4. Run it against a staged executable with `python scripts/check_playback.py "<player path>" "<manifest path>"`.

Both development builds passed all six GUI cases and their full CTest suites (Basic 7/7, Pro 9/9). The installed packages run separately in the desktop matrix.

The check uses Qt Quick software rendering. A frame reaching the video sink does not establish hardware acceleration, physical display sync or discrete speaker routing. Record those observations separately with the GPU, driver, speaker configuration and selected decoder.

### v0.2.0 playback work, 26 December 2026

Windows 11 x64, MSVC 19.42, Qt 6.8.3, Debug, FFmpeg n8.1.4-49-gaa9f7a5289-20261226. The SDK inventory matched all 18 local demuxer families in the reader. FFmpeg decoded all 22 new synthetic clips to completion. The [format generator](tests/fixtures/generate_formats.py) and [fixture notes](tests/fixtures/README.md) describe their sources.

All seven Basic and nine Pro CTest suites passed, along with six Python tests. The controller tests exercised 20 format samples through open, pause, seek and EOF. They also checked six- and eight-channel playback and stereo downmix with a fake sink, switching between video angles, software playback of HD FFV1 with acceleration enabled, and recovery from missing decoders, incomplete headers and blocked inputs. The Qt Quick test selected a different angle through the Video menu.

These are development builds. Repeat the checks with the downloadable packages on each platform and record physical audio routing, display output and GPU behavior separately.

### Earlier baseline

Windows x64, Ryzen 9 5950X, MSVC 14.42, Qt 6.8.3, Debug, FFmpeg n8.1.4-43-gfc652537fd-20261222. Both CTest suites passed (Basic 7, Pro 9). With the Qt SDK on PATH, set QT_PLUGIN_PATH to its plugins directory and QML_IMPORT_PATH to its qml directory so Qt Quick Test can load the offscreen platform.

The reader_cycles test reopens the 1.28 s MP4 100 times, seeks to 535 ms and decodes each stream to completion. The native sanitizer jobs repeat this check. It measures reader lifetime separately from the Qt controller's rapid seek and stop test.

Run the following from the build directory (use the tests subdirectory on platforms that put executables there).

```sh
./test_playback_probe hls https://demo.unified-streaming.com/k8s/live/stable/live.isml/.m3u8
./test_playback_probe dash https://demo.unified-streaming.com/k8s/live/stable/live.isml/.mpd
```

Both live feeds produced 76 video frames and 142 audio blocks in separate reader passes. A moving local FFmpeg DASH and HLS presentation also passed. This checks decode and timestamp progress. The two workers can start at different live edges. Verify their sync on the playback device.

## Device measurements

Generate the reference with `python scripts/sync_check.py generate build/flash-click.mkv`. It contains ten minutes of 1080p30 video with a one-frame flash and a 40 ms tone every two seconds. Record the full screen and speaker output together with a calibrated capture device, first during ordinary playback and again during a Pro conversion. Keep the screen filling the capture, with quiet audio between clicks. Use a constant capture rate of at least 60 fps. Run `python scripts/sync_check.py score capture.mkv` on each recording. Record the machine, OS, build, audio device, display, clip, conversion profile and both results. The 95th percentile of absolute offsets after startup must be at most 50 ms.

Scoring the generated source itself measured 0.02 ms at the 95th percentile over 299 pairs after startup. Physical output sync, HDR display accuracy, authored disc playback and clean-machine installations remain unverified. The disc controller test uses a mock VIDEO_TS directory. Windows package checks used existing staged copies.

## Distribution review

The Windows SDK reports shared libraries, version 3 enabled and libx264 and libx265 disabled. Linux distribution and Homebrew builds can differ. Keep the existing package sources and check the actual FFmpeg configuration, Qt module licenses and transitive libraries for each platform. The package audit records file digests and checks edition boundaries. [Component references](packaging/THIRD_PARTY.md) are an inventory starting point. Collect the matching license texts, copyright notices, corresponding sources, patches and build instructions for each shipped version. Review GPL-enabled configurations separately before relying on an LGPL distribution model. See [FFmpeg licensing](https://ffmpeg.org/legal.html) and [Qt obligations](https://www.qt.io/development/open-source-lgpl-obligations).

[Wonderful Apps Limited uses Kadrio AI](https://www.kadrioai.com/home/terms-of-use). The public name search cannot establish trademark availability in the intended markets.
