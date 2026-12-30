# Kadrio

Kadrio is a desktop media player built with a C17 engine, FFmpeg libraries, and Qt Quick. Both editions play local files and direct HTTP/HTTPS media streams with synchronized audio and video, pause and seek, and show track details. Kadrio Pro also exports local video, audio and subtitles.

[User guide](USER_GUIDE.md) · [Subtitles](USER_GUIDE.md#subtitles) · [Roadmap](#missing-features-by-priority) · [Installation](USER_GUIDE.md#install-and-start) · [Playlists](USER_GUIDE.md#playlists) · [Keyboard shortcuts](USER_GUIDE.md#keyboard-shortcuts) · [Pro conversion](USER_GUIDE.md#convert-in-kadrio-pro) · [Troubleshooting](USER_GUIDE.md#troubleshooting)

## Supported media

Both editions can open HTTP/HTTPS media URLs, including unencrypted HLS playlists and DASH manifests when supported by the installed FFmpeg libraries. The **Media files** filter and **Add folder** recognize the local formats listed here.

| Format | Extension | Example video | Example audio |
| --- | --- | --- | --- |
| MPEG-4 | `.mp4`, `.m4v`, `.mov`, `.m4a`, `.3gp`, `.3g2` | H.264 (AVC) | AAC |
| Matroska | `.mkv`, `.mka` | H.264 (AVC) | AAC |
| WebM | `.webm` | VP9 | Opus |
| AVI | `.avi` | MPEG-4 Part 2 | MP3 |
| MPEG transport/program stream | `.ts`, `.mts`, `.m2ts`, `.mpg`, `.mpeg` | H.264 (AVC) | AAC |
| MP3 | `.mp3` | — | MP3 |
| WAV | `.wav` | — | PCM |
| Audio | `.flac`, `.ogg`, `.oga`, `.opus`, `.aac` | — | FLAC, Vorbis, Opus or AAC |
| Windows Media | `.asf`, `.wmv`, `.wma` | WMV | WMA |
| Flash Video, NUT, Ogg video | `.flv`, `.nut`, `.ogv` | FLV1, MPEG-4 Part 2, Theora | — |
| AIFF, Core Audio, WavPack | `.aif`, `.aiff`, `.caf`, `.wv` | — | PCM, WavPack |
| Dolby Digital audio | `.ac3`, `.eac3` | — | AC-3, E-AC-3 |

Playback depends on the codecs inside the file and the FFmpeg decoders in your build. See the [user guide](USER_GUIDE.md#supported-media) for more codec examples and playback limits.

**Subtitles** work in both editions. Open an SRT, WebVTT, ASS or PGS (.sup) file, or choose an embedded text or bitmap track under **Video → Subtitles**. Press **V** to hide or show captions and **Ctrl+Shift+T** to adjust [timing and style](USER_GUIDE.md#subtitles).

**Pro export** creates WebM or MP4 video, copies selected streams to MKV, extracts audio to MP3, or exports text and bitmap subtitles to SRT and SUP.

Both editions try hardware decoding for HD video and fall back to software decoding if the selected backend cannot handle a file. Supported backends are D3D11VA on Windows, VideoToolbox on macOS, and VA-API or CUDA on Linux. For compatible SDR video, native YUV frames can go directly to the video output without an intermediate RGBA conversion. See [hardware decoding](USER_GUIDE.md#hardware-decoding) for settings and platform details.

HDR10 (PQ) and HLG P010 frames preserve BT.2020 and transfer metadata through Qt's native video output. HDR requires a GPU-backed Qt video path and an HDR-capable display with HDR enabled in the operating system. Software playback maps PQ and HLG to SDR. When available, it uses HDR10+ MaxSCL or Dolby Vision source peak data for compatible base layers. Full dynamic metadata rendering and Dolby Vision reshaping are unavailable. Pro can encode PQ and HLG as 10-bit VP9 WebM or copy streams to MKV. WebM does not preserve dynamic metadata.

Choose **Media → Open disc folder** and select a mounted, unencrypted disc or its VIDEO_TS or BDMV folder. Kadrio queues DVD title parts (skipping menu VOBs) or Blu-ray M2TS clips in filename order. Chapters, menus, seamless branching and decryption are unavailable.

## Build and run

Use CMake 3.24 or newer, Ninja, a C17/C++20 toolchain, Qt 6.8 or newer with Quick, Quick Controls, Multimedia, Concurrent, Test and Quick Test, and FFmpeg 6 or newer with development headers for avformat, avcodec, avutil, swresample and swscale.

Both editions also require libass for styled subtitles.

- On macOS with Homebrew, run `brew install cmake ninja qtdeclarative qtmultimedia ffmpeg libass`.
- On Ubuntu, install `libavformat-dev libavcodec-dev libavutil-dev libswresample-dev libswscale-dev libass-dev` alongside the Qt SDK.
- On Windows, point `FFMPEG_ROOT` at a shared desktop build containing `include/`, `lib/` and `bin/`. Run `vcpkg install libass:x64-windows` and set `LIBASS_ROOT` to the resulting `installed/x64-windows` directory. Add both SDKs’ `bin/` directories to `PATH`.

For a separate Qt SDK, set `CMAKE_PREFIX_PATH` to its desktop kit directory.

```sh
cmake --preset basic
cmake --build --preset basic
ctest --preset basic
cmake --install build/basic
```

On macOS, run `open install/basic/Kadrio.app`. On Linux and Windows, launch `Kadrio` or `Kadrio.exe` from `install/basic/bin/`. These development installs use the local Qt and FFmpeg shared libraries.

Replace `basic` with `pro` to build the separate Pro edition. Its macOS app is `install/pro/Kadrio Pro.app`. Pro requires an FFmpeg executable with the WebM muxer, libvpx-vp9 and libopus. CMake looks in `FFMPEG_ROOT/bin` and on the build machine's path. Set `-DKADRIO_FFMPEG=/absolute/path/to/ffmpeg` to choose a specific build. Pro runs the copy beside the player executable and shows export profiles only when its required encoders and muxers are present. Basic only needs the playback libraries.

### Clean build outputs

Close running Kadrio copies first. Clean one configured build with `cmake --build build/basic --target clean`. To clean every configured Kadrio build directly under `build/`, run this in Visual Studio Developer PowerShell from the repository root.

```powershell
Get-ChildItem -LiteralPath build -Directory | ForEach-Object {
    $cache = Join-Path $_.FullName CMakeCache.txt
    if ((Test-Path -LiteralPath $cache) -and
        (Select-String -LiteralPath $cache -Pattern '^CMAKE_PROJECT_NAME:STATIC=Kadrio$' -Quiet)) {
        cmake --build $_.FullName --target clean
        if ($LASTEXITCODE) { throw "Clean failed for $($_.Name)" }
    }
}
```

This keeps CMake configuration, downloaded SDKs, installation trees, and runtime libraries. Removing the entire `build/` folder also removes any SDKs stored there.

## Download a build

Visit [Kadrio downloads](https://azenkwed.github.io/kadrio/#downloads) for Basic and Pro. The main button suggests Basic for your desktop OS. **All downloads** lists Windows x64, macOS Apple silicon and Linux x64. Extract the downloaded ZIP or tarball once.

Release archive names follow `kadrio-<OS>-<version>-<edition>`, such as `kadrio-Windows-v0.1.15-basic.zip`. Windows uses ZIP archives. macOS and Linux use tar.gz archives.

### Workflow artifacts

Open [Desktop in GitHub Actions](https://github.com/azenkwed/kadrio/actions/workflows/desktop.yml) and select a successful push to `main` or a manual run. Under **Artifacts**, choose the edition and operating system. Extract the downloaded artifact and the archive inside it. Keep the application and its runtime files together.

- On Windows, launch the executable in the extracted ZIP.
- On Linux, run the executable under `bin/` in the extracted tarball. Builds target Ubuntu 24.04 and use host graphics, audio and system libraries.
- On macOS, open the app in the extracted tarball. Development bundles use an ad hoc signature and are not notarized.

Desktop assigns one release tag per push to `main`. If any commit subject starts with `feat:` or `feat(scope):`, the minor version advances and the patch resets to zero (for example, `v0.5.2` → `v0.6.0`). Fixes, maintenance and other pushes increment the patch (`v0.5.2` → `v0.5.3`). Keep the feature prefix on squash commits. The CMake project version sets a minimum for new releases. Other branches get development tags with the workflow run ID, such as `v0.6.0-dev.12345`.

Archive filenames include the OS, version tag and edition.

After all six builds and both sanitizer jobs pass, Desktop publishes the tagged `main` build to GitHub Releases and updates the download page. A failed build keeps its tag for troubleshooting. Rerunning the workflow reuses the tag. Manually pushed `v*` tags also trigger a release build.

After a successful publication, Desktop keeps the three most recently published GitHub releases, including any prereleases. It deletes older releases and their attached downloads. Drafts and Git tags are preserved, so earlier source versions remain available.

## Try playback

Drop [the sample MP4](tests/fixtures/av.mp4) onto the window to play it. If no audio device is available, choose **Play without audio** in the message above the controls. Choose **Media → Play demo** for a 90-second animated test scene. Press **Space** to pause or resume. Drag the timeline or use the arrow keys to seek. Double-click the video or press **F** for fullscreen; the playlist closes when fullscreen starts. Press **Escape** to exit.

Choose **Video → Video track** to change angles in a [multi-video file](tests/fixtures/angles.mp4). Choose **Audio → Audio track** to change languages while playing or paused. Try [the two-track clip](tests/fixtures/tracks.mp4) to switch between a tone and silence. The player preserves the current position. It also handles quarter-turn rotation, non-square pixels and variable frame durations.

Use **Media → Open recent** to resume an unfinished file and **Media → Saved playlists** to save or append a queue. Manage [history and preferences](USER_GUIDE.md#history-and-preferences) under **View → Preferences**.

Use **View → Preferences → Save locations** to set the screenshot folder. Pro also supports a default export folder and individual video, audio, GIF, MP4 clip and subtitle folders. **Meme clips** sets starting options for new clips.

The **Playback** menu includes speed, repeat, shuffle and frame stepping. Press **[** or **]** to change speed, **=** for normal speed, and **,** or **.** to inspect adjacent frames. See [playback controls](USER_GUIDE.md#playback-controls) for details.

Choose **Audio → Output device and sync** to follow the system default, select a specific device, adjust audio delay or enable 5.1/7.1 output when supported by the device. Both editions [reconnect automatically](USER_GUIDE.md#audio-output-and-sync) when the selected output returns.

The same dialog has a three-band bass, mid and treble equalizer with ±12 dB adjustment. Equalizer settings persist between launches.

Open **View → File details** to inspect the file size, duration, format and tracks. The dialog marks the selected video and audio tracks. Press **Ctrl+I** on Windows or Linux, or **Command+I** on macOS.

Choose **Help → About Kadrio** to see the installed version or check GitHub Releases for a newer version. The dialog links to the release downloads; updates are not installed automatically.

Save the current video frame as a PNG with **Video → Save screenshot** or **Ctrl+Alt+S**.

Choose **Video → Picture controls** to adjust brightness, contrast or saturation. The settings persist on this computer; changing them switches the current video to software processing.

Open **View → Picture-in-picture** to keep a compact, always-on-top video window visible while you use other applications. It follows the active video and hides automatically when you close the PiP window.

Use **Media → Add files** to queue files without interrupting playback. Use the previous and next transport buttons or **Ctrl+Left** and **Ctrl+Right** to move between queued items. Open **View → Playlist** and use **Clear playlist** to stop playback and empty the queue; this does not delete media files or saved playlists. Use the menu beside any item to move or remove it. With the list focused, use **Up** and **Down** to browse, **Enter** to play, **Alt+Up** or **Alt+Down** to reorder, and **Delete** or **Backspace** to remove an entry. If a file fails to open, choose **Retry** or **Skip** to continue to the next item.

Choose **Media → Add folder** or **Add folder** in the playlist to include subfolders. Kadrio appends readable MP4, M4V, MOV, MKV, MKA, WebM, M4A, 3GP, 3G2, AVI, TS, MTS, M2TS, MPG, MPEG, MP3, WAV, FLAC, OGG, OGA, OPUS, AAC, ASF and WMV files in alphabetical order by path. Hidden entries and symbolic links are skipped. Playback continues while Kadrio scans. If the playlist was empty, press **Play** to start the first file.

Choose **Media → Open network stream** for HTTP/HTTPS media, HLS or DASH. All referenced resources must also use HTTP/HTTPS. URLs with embedded credentials are rejected.

Playback decodes audio to the selected device format and presents timestamped frames through Qt Multimedia. Bounded queues keep memory use predictable and paused seeks discard old output. Engine and controller tests use fake devices to check buffering, cancellation, track timing and rapid seeks. The native reader test decodes the complete MP4 into test sinks and verifies frame order and the final audio sample count. See [fixture generation](tests/fixtures/README.md) and [the implementation plan](PLAYER_DESIGN.md).

Hardware decoding and direct YUV presentation are implemented for the platform backends listed above. Pro saves its conversion queue between launches. After an interrupted conversion, it rechecks the source and restarts that job from the beginning. **Media → Queue folder for WebM conversion** adds supported SDR and HDR videos from a folder and its subfolders. Output follows the Video folder preference, initially beside each source.

## Export media in Pro

Choose **Media → Export meme clip** for a [cropped, captioned GIF or MP4](USER_GUIDE.md#export-a-meme-clip-in-kadrio-pro). Select a local SDR video at least two seconds long.

1. Open a file and choose **Media → Convert**. The export profile list shows formats supported by the source and bundled FFmpeg.
2. Select video, audio or subtitle tracks for the chosen profile. MP4 uses H.264 and optional stereo AAC; MKV copies selected video and audio streams; MP3 extracts one audio track; SRT and SUP export text and bitmap subtitles.
3. Choose an unused filename with the profile's extension and select **Export** or **Queue export**. WebM uses VP9 at CRF 32 with optional stereo Opus at 128 kb/s.
4. Choose **Hide** to keep using the player. Reopen the export dialog to check progress or cancel. Switching playlist items leaves the job running.
5. After verification, choose **Play result** for video output or **New conversion** to export the current playlist item again.

Use **Media → Queue current video** to add the current video as WebM, **Queue export** to enqueue the selected profile, or **Media → Queue folder for WebM conversion** to batch a folder. Jobs run in submission order, one at a time. If a job fails, retry it or choose **Start next**. Queued and completed jobs are saved between launches. On quit, Pro can save the queue; an interrupted active conversion restarts from the beginning after checking the source again.

Pro encodes and checks the result in the system temporary folder. Keep enough free space there for the full export. Pro then copies the verified file to the destination in the background and renames it when the transfer finishes. If the transfer fails or another file takes the name, choose **Save as** to retry on another drive or in another folder without encoding again.

## Roadmap to 1.0

The next priorities are playback compatibility, reliable streaming and verification of Pro exports on Windows, macOS and Linux. See the [proposed milestones and release checklist](ROADMAP.md) for what remains in each edition and which features could follow 1.0.

## Website and downloads

GitHub Pages publishes `site/` after the Desktop builds and sanitizer tests pass on `main`. The workflow assembles both editions under `site/builds/windows/`, `site/builds/macos/` and `site/builds/linux/`. Archive filenames and the displayed page version use the release tag. Archives and `SHA256SUMS` are generated during deployment and excluded from Git.

To preview with working downloads, use Python 3.11+, Node.js 20+ and a successful Desktop run ID. Start with an empty artifact directory.

```sh
gh run download RUN_ID --pattern 'kadrio-*' -D build/site-download
python scripts/prepare_site.py build/site-download
node --test tests/site.test.mjs
python -m http.server 8000 --bind 127.0.0.1 --directory site
```

## Application icon

Edit [the vector source](packaging/icons/kadrio.svg) and run `sh packaging/icons/generate.sh` on macOS with librsvg and ImageMagick installed. The generated PNG, ICNS and ICO assets are shared by both editions.
