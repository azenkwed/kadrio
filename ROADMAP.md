# Kadrio roadmap to 1.0

The v0.2.0 local playback compatibility milestone is complete. Both editions now offer **Playback → Chapters** for MP4 and MKV and **Playback → A–B repeat**. The [v0.3.0 regression results](QUALIFICATION.md#v030-local-regression-checks-29-december-2026) cover playlist transitions, rapid seeks across codecs, folder imports and streaming interruptions. Tests requiring external services, physical network storage or specialized hardware are scheduled for v0.9.0 release qualification.

## Playlist and Bookmarks tabs

Basic and Pro share a resizable side panel with **Playlist** and **Bookmarks** tabs. The Bookmarks tab lists saved moments for the current movie.

- Adjacent toolbar icons open their corresponding tabs. **Media → Show bookmarks** and **Ctrl+Shift+B** also open the Bookmarks tab.
- **Bookmark this moment** in the video's right-click menu saves the time of the click, even if playback continues while the menu is open.
- Users can jump to, rename and delete bookmarks. Pro also offers the scissors button for eligible clips.

## Preferences, editor and playlist work

- [Preferences, export folders and themes](docs/preferences.md) includes Kadrio Dark, Kadrio Light, Midnight Black, Ocean Blue, High Contrast, automatic system appearance, adjustable interface scaling from 75% to 200%, customisable shortcuts for 34 commands, eleven interface languages with International English fallback and a screenshot folder. Pro adds export folders and meme clip defaults.

- [Meme clip export](docs/animated-gif-export.md) gives Pro users one editor for 1–10 second GIFs and MP4 clips with an optional longer range, including movable crop and trim handles, 9:16, 1:1, 16:9 and freeform crops, platform presets, optional captions, quality and file-size choices, MP4 audio control, and result preview.
- [Manual playlist ordering](docs/playlist-reordering.md) supports dragging a row by its grip, keyboard shortcuts and the row menu in both editions.
- Both editions support filename search, Audio and Video filters by extension, and sorting the full queue by name.

### Playback reliability in v0.3.0

Basic and Pro should play an entire season without a restart. Start with the following checks on Windows, macOS and Linux.

- Detect a stalled video queue while the audio clock advances. Respect frame timestamps, long stills, black scenes, pauses, seeks and track endings. Reopen at the current position, fall back to software decoding and reset video output if presentation fails. Bound retries and explain failures.
- Cancel old readers and clear stale output when changing files. Alternate HEVC and H.264, audio-only files and broken inputs. Repeat after seeking and check memory, thread counts and sync.
- Add **View → Playback statistics** (Ctrl+J) with **Copy diagnostics**. Show codec, dimensions, decoder, renderer, source and displayed frame rates, dropped frames, A/V offset, buffer levels, source type, read speed and recovery history as measurements become available. Omit private paths and URLs.
- Exercise bounded buffering with throttled reads. Show buffering progress and keep pause, seek and cancellation responsive during interruptions.

### Seeking in v0.3.0

Prioritize accurate long jumps in Basic and Pro. Align the timeline with the handle's travel, show the selected time during slow seeks and reuse open MP4 and Matroska inputs with local fixtures. Check forward and backward jumps, rapid changes of target, paused silence and playback after seeking.

### Progressive playlist loading for v0.3.0

Basic and Pro now show “Scanning folder…”, a running file count and a cancel button as soon as the scan starts.

- The playlist adds up to 40 files at a time. Users can browse and play entries during the scan. Visible local files load duration and format details separately.
- Cancelling keeps the entries already listed and leaves playback running. Clearing the playlist also stops the scan. An empty or unreadable folder shows an error in the playlist.

Automated tests cover a nested folder with 1,000 entries, edits during import and cancellation during playback.

### Streaming in v0.3.0

The [loopback test](tests/network_playback.py) checks HTTP retries, timeout and cancellation. It also compares three seconds of HLS audio and video against uninterrupted playback after temporary playlist and segment failures, and checks cancellation during a stalled segment.

On-demand DASH playback retries a gap of at least half a second once when packet timing is available. The DASH test covers temporary audio and video segment failures, a missing segment and cancellation. CTest skips it when the linked FFmpeg lacks the DASH demuxer.

## 0.2.0 release notes

Both editions expand local playback coverage, including WavPack, AIFF, CAF, AC-3 and E-AC-3. Use the Video menu to switch angles on files with multiple video tracks. The player can fall back to software decoding for unsupported hardware formats. Available decoders and audio layouts depend on the platform and output device.

All [six packaged builds](QUALIFICATION.md#local-compatibility-milestone-29-december-2026) passed 27 checks each, including angle and audio switching, multichannel file details and rejection of corrupt or unsupported inputs. Physical A/V timing and discrete 5.1 and 7.1 speaker routing remain unverified. These checks move to v0.9.0 release qualification. Use the [measurement guide](docs/Kadrio-Physical-Playback-Guide.pdf) or its [editable worksheet](docs/Kadrio-Physical-Playback-Guide.docx).

### Playback controls in v0.4.0

Basic and Pro now support preferred audio and subtitle languages, timeline thumbnails, forced subtitle detection, configurable mouse-wheel seeking, a sleep timer, aspect ratio controls, [video zoom and pan](USER_GUIDE.md#open-and-play-media) and optional [automatic episode queuing](USER_GUIDE.md#playlists) for numbered local videos.

## Proposed milestones

The release baseline is **v0.5.0**. Both editions share playback work. Only Pro includes conversion.

Desktop assigns one version per push to `main`. A commit subject starting with `feat:` or `feat(scope):` anywhere in the push advances the minor version and resets the patch to zero. Other pushes increment the patch. For example, a fix after v0.5.0 yields v0.5.1 and a subsequent feature yields v0.6.0. Rebuilding a tagged commit reuses its tag. The CMake project version sets a minimum for new releases. The milestones below describe planned work, which may span several releases.

| Target | Work remaining | How to verify it |
| --- | --- | --- |
| v0.3.0 | Maintain chapter navigation, A–B repeat, multi-item playback, seeking and large playlist imports. Track DASH availability per platform. | Repeat the [local regression checks](QUALIFICATION.md#v030-local-regression-checks-29-december-2026) on each build. The current macOS FFmpeg build skips DASH. |
| v0.4.0 | Maintain playback controls and forced subtitle selection. | Check track fallback, preview accuracy, episode order, framing, timer and wheel actions. Check text and bitmap timing, styling and forced tracks. |
| v0.5.0 | Maintain Pro export and recovery coverage. | Repeat the [packaged encoder checks](QUALIFICATION.md#pro-conversion-checks-for-v050) on all three platforms. |
| v0.6.0 | Refine the interface, expand theme choices and improve accessibility. | Check keyboard navigation, focus indicators, screen-reader labels, contrast and translated layouts in both editions. |
| v0.7.0 | Improve performance, memory use and hardware acceleration. | Measure startup, seek latency, memory growth and frame drops with hardware decoding on and off. Verify software fallback. |
| v0.8.0 | Expand playback controls and Pro conversion workflows. | Select features against user feedback, add playback and export fixtures, and repeat queue recovery and Basic edition boundary checks. |
| v0.9.0 | Qualify release candidates on clean machines, run external service and hardware checks, and complete distribution review. | Record results for both editions against the checklist below. |
| v1.0.0 | Publish stable Basic and Pro builds. | Match the downloads, checksums, supported features and known limitations to the tested packages. |

### Features that could follow 1.0

- **Additional streaming protocols.** Evaluate RTMP, UDP, SRT and RIST individually. Network playback currently accepts HTTP(S).
- **Advanced GPU enhancement and optional AI upscaling.** Compare image quality, latency, power use and smooth playback with ordinary scaling across hardware tiers.
- **Disc navigation.** Kadrio queues files from unencrypted DVD and Blu-ray folders in filename order. Menus, chapters and seamless branching remain open.
- **Dynamic HDR.** Kadrio supports HDR10 and HLG output and can map them to SDR in software. Full HDR10+ dynamic metadata rendering and Dolby Vision reshaping remain open.

Deferring these enhancements still leaves the existing disc and HDR paths to verify.

## Release checklist

Record the build, platform, device and results in [QUALIFICATION.md](QUALIFICATION.md). Use the [acceptance tests in the implementation plan](PLAYER_DESIGN.md#6-implementation-order-and-acceptance-tests) for expected behavior.

### Playback in both editions

- [ ] Measure physical screen and speaker output during ten minutes of 1080p30 playback. After startup, the 95th percentile of absolute A/V offset must be at most 50 ms.
- [ ] Repeat the measurement during a Pro conversion and meet the same target.
- [ ] Verify HDR10 and HLG on HDR displays and check software tone mapping on SDR displays.
- [ ] Confirm DASH demuxer availability in each package. Verify live HLS and DASH playback on devices, including sustained sync and recovery after interruption.
- [ ] On a physical NAS or slow external drive, check folder scan progress and cancellation, buffering, seek latency and playback responsiveness.
- [ ] Check discrete 5.1 and 7.1 speaker routing. Compare optional GPU sharpening on integrated and discrete GPUs and verify software fallback.
- [ ] Check playback from real, unencrypted DVD and Blu-ray folder layouts.

### Pro conversion

- [x] Verify WebM, MP4, MKV, MP3, GIF, SRT and SUP with the packaged encoders on Windows, macOS and Linux. Check selected tracks, timing and full media decoding or subtitle readability.
- [ ] Confirm unavailable profiles stay hidden on clean installations with limited encoder capabilities.
- [ ] Check cancellation, disk exhaustion, encoder crashes, interrupted queue recovery and destination conflicts. Confirm playback continues and existing files remain intact.

### Packaging and distribution

- [ ] Install and launch both editions on clean Windows, macOS and Linux systems without developer tools. Confirm Basic excludes the converter and Pro still plays media if its encoder is missing.
- [ ] Archive each package's FFmpeg capability manifest and compare it with the published feature list.
- [ ] Review the shipped Qt modules, FFmpeg builds, codecs and dependencies. Collect applicable notices, license texts, sources, patches and build instructions using the [component inventory](packaging/THIRD_PARTY.md).
- [ ] Confirm availability of the Kadrio name in the intended markets.
- [ ] Complete applicable signing and notarization steps and verify the downloaded packages on each platform.

## Completion estimates at v0.1.32

The initial engineering estimate was **80–85% overall** toward the proposed 1.0 scope. These figures are subjective estimates, independent of test coverage. Use the checklist and recorded results to decide release readiness.

| Area | Estimated completion |
| --- | ---: |
| Core playback engine | 95% |
| Desktop interface | 90% |
| Playlist and media management | 90% |
| Pro conversion | 90% |
| FFplay feature parity | 65% |
| Automated testing | 85% |
| Packaging and continuous integration | 90% |
| Production qualification | 55% |
| Commercial readiness | 50% |
