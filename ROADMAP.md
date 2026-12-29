# Kadrio roadmap to 1.0

As of 26 December 2026, [v0.1.32](https://github.com/azenkwed/kadrio/releases/tag/v0.1.32) is available for Windows, macOS and Linux. The [desktop workflow passed](https://github.com/azenkwed/kadrio/actions/runs/51880067463). The main remaining work is to verify playback and conversion in the packages people download, especially on real audio and video hardware.

## Playlist and Bookmarks tabs

Basic and Pro share a side panel with **Playlist** and **Bookmarks** tabs. The Bookmarks tab lists saved moments for the current movie.

- Adjacent toolbar icons open their corresponding tabs. **Media → Show bookmarks** and **Ctrl+Shift+B** also open the Bookmarks tab.
- **Bookmark this moment** in the video's right-click menu saves the time of the click, even if playback continues while the menu is open.
- Users can jump to, rename and delete bookmarks. Pro also offers the scissors button for eligible clips.

## Preferences, editor and playlist work

- [Preferences, export folders and themes](docs/preferences.md) includes Kadrio Dark, system language selection with English fallback and a screenshot folder. Pro adds export folders and meme clip defaults. Additional themes and translation catalogs are future work.

- [Meme clip export](docs/animated-gif-export.md) gives Pro users one editor for 1–10 second GIFs and MP4 clips with an optional longer range, including movable crop and trim handles, 9:16, 1:1, 16:9 and freeform crops, platform presets, optional captions, quality and file-size choices, MP4 audio control, and result preview.
- [Manual playlist ordering](docs/playlist-reordering.md) supports dragging a row by its grip, keyboard shortcuts and the row menu in both editions.
- Both editions support filename search, Audio and Video filters by extension, and sorting the full queue by name.

### Playback reliability in v0.3.0

Basic and Pro should play an entire season without a restart. Start with the following checks on Windows, macOS and Linux.

- Detect a stalled video queue while the audio clock advances. Respect frame timestamps, long stills, black scenes, pauses, seeks and track endings. Reopen at the current position, fall back to software decoding and reset video output if presentation fails. Bound retries and explain failures.
- Cancel old readers and clear stale output when changing files. Alternate HEVC and H.264, audio-only files and broken inputs. Repeat after seeking and check memory, thread counts and sync.
- Add **View → Playback statistics** (Ctrl+J) with **Copy diagnostics**. Show codec, dimensions, decoder, renderer, source and displayed frame rates, dropped frames, A/V offset, buffer levels, source type, read speed and recovery history as measurements become available. Omit private paths and URLs.
- Buffer slow NAS reads within a memory limit. Show buffering progress and keep pause, seek and cancellation responsive during interruptions.
- Offer optional real-time GPU upscaling with mild sharpening for low-resolution video. Default to ordinary scaling and fall back automatically when unsupported or too slow. Compare quality, dropped frames and sync on integrated and discrete GPUs and verify software rendering.

### Seeking in v0.3.0

Prioritize accurate long jumps in Basic and Pro. Align the timeline with the handle's travel, show the selected time during slow seeks and reuse open MP4 and Matroska inputs on local and mounted drives. Check forward and backward jumps, rapid changes of target, paused silence and playback after seeking. Repeat on a physical NAS to measure network latency.

### Progressive playlist loading for v0.3.0

Basic and Pro now show “Scanning folder…”, a running file count and a cancel button as soon as the scan starts.

- The playlist adds up to 40 files at a time. Users can browse and play entries during the scan. Visible local files load duration and format details separately.
- Cancelling keeps the entries already listed and leaves playback running. Clearing the playlist also stops the scan. An empty or unreadable folder shows an error in the playlist.

Automated tests cover a nested folder with 1,000 entries, edits during import and cancellation during playback. A manual check on a slow external or network drive remains open. Check how quickly the first row appears, whether the count updates steadily and whether cancelling interrupts playback.

### Streaming in v0.3.0

The [loopback test](tests/network_playback.py) checks HTTP retries, timeout and cancellation. It also compares three seconds of HLS audio and video against uninterrupted playback after temporary playlist and segment failures, and checks cancellation during a stalled segment.

On-demand DASH playback retries a gap of at least half a second once when packet timing is available. The DASH test covers temporary audio and video segment failures, a missing segment and cancellation. CTest skips it when the linked FFmpeg lacks the DASH demuxer.

- Verify DASH availability in each package. Check sustained live HLS and DASH sync and recovery on playback devices.
- Evaluate RTMP, UDP, SRT and RIST individually and document each decision. Network playback currently accepts HTTP(S) only.

## 0.2.0 release notes

Both editions expand local playback coverage, including WavPack, AIFF, CAF, AC-3 and E-AC-3. Use the Video menu to switch angles on files with multiple video tracks. The player can fall back to software decoding for unsupported hardware formats. Available decoders and audio layouts depend on the platform and output device.

The [six packaged builds](https://github.com/azenkwed/kadrio/actions/runs/52146885228) passed automated playback checks. Physical A/V timing and discrete 5.1 and 7.1 speaker routing remain unverified. These checks move to v0.9.0 release qualification. Use the [measurement guide](docs/Kadrio-Physical-Playback-Guide.pdf) or its [editable worksheet](docs/Kadrio-Physical-Playback-Guide.docx).

## Proposed milestones

Version numbers indicate a suggested order. Release dates are open. Both editions share playback work. Only Pro includes conversion.

| Target | Work remaining | How to verify it |
| --- | --- | --- |
| v0.2.0 | Expand playback compatibility. Compare each package's FFmpeg capabilities with the formats, codecs and track choices available in Kadrio. | Test representative files through the GUI, including multiple tracks, unusual channel layouts and unsupported inputs. Record results and deliberate exclusions in the [FFplay parity tracker](FFPLAY_PARITY.md). |
| v0.3.0 | Prioritize [playback reliability](#playback-reliability-in-v030), diagnostics, NAS buffering, accurate seeking and optional enhancement. Add [progressive playlist loading](#progressive-playlist-loading-for-v030). Improve HTTP(S), HLS and DASH reliability. Evaluate RTMP, UDP, SRT and RIST individually. | Verify visible progress, playback and cancellation during folder scans. Test live sync, timeouts, cancellation and reconnection on controlled streams. Document which protocols the player accepts. |
| v0.4.0 | Add timeline thumbnails, MP4/MKV chapters, A–B repeat, automatic next episode, preferred audio and subtitle languages, zoom and pan, aspect ratio overrides (Original, 16:9, 4:3, Fill, Stretch), a sleep timer and configurable wheel controls for volume or seeking. Expand subtitles and assess disc navigation and dynamic HDR. | Check preview accuracy, chapter jumps, repeat boundaries, episode order, track fallback, framing, timer and wheel actions. Check text and bitmap timing, styling and forced tracks. Test mounted disc folders and HDR output on physical devices. |
| v0.5.0 | Verify Pro exports, batch jobs and recovery with each bundled FFmpeg build. | Check every enabled profile and repeat failure and recovery tests on each platform. |
| v0.6.0 | Evaluate advanced GPU enhancement and optional AI upscaling. | Compare image quality, latency, power use and smooth playback with ordinary scaling across hardware tiers. |
| v0.9.0 | Qualify release candidates on clean machines and complete distribution review. | Record results for both editions against the checklist below. |
| v1.0.0 | Publish stable Basic and Pro builds. | Match the downloads, checksums, supported features and known limitations to the tested packages. |

### Features that could follow 1.0

- **Disc navigation.** Kadrio queues files from unencrypted DVD and Blu-ray folders in filename order. Menus, chapters and seamless branching remain open.
- **Dynamic HDR.** Kadrio supports HDR10 and HLG output and can map them to SDR in software. Full HDR10+ dynamic metadata rendering and Dolby Vision reshaping remain open.

Deferring these enhancements still leaves the existing disc and HDR paths to verify.

## Release checklist

Record the build, platform, device and results in [QUALIFICATION.md](QUALIFICATION.md). Use the [acceptance tests in the implementation plan](PLAYER_DESIGN.md#6-implementation-order-and-acceptance-tests) for expected behavior.

### Playback in both editions

- [ ] Measure physical screen and speaker output during ten minutes of 1080p30 playback. After startup, the 95th percentile of absolute A/V offset must be at most 50 ms.
- [ ] Repeat the measurement during a Pro conversion and meet the same target.
- [ ] Verify HDR10 and HLG on HDR displays and check software tone mapping on SDR displays.
- [ ] Verify live HLS and DASH playback on devices, including sustained sync and recovery after interruption. Existing reader probes confirm decoding and timestamp progress only.
- [ ] Check playback from real, unencrypted DVD and Blu-ray folder layouts.

### Pro conversion

- [ ] Test WebM, MP4, MKV, MP3, SRT and SUP wherever enabled. Verify selected tracks, timing and full media decoding or subtitle readability. Hide unavailable profiles.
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
