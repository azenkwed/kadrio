# FFplay and FFmpeg GUI parity tracker

**Purpose:** track the remaining work to make Kadrio a polished desktop GUI over FFplay for playback and FFmpeg for conversion.

**Baseline reviewed:** 2026-12-25, repository commit 4061f4c. Keep this file current with every parity change; record the commit, platform and test evidence in the relevant row.

## 0.3.0 network playback work

The [loopback test](tests/network_playback.py) exercises HTTP inspection in the native reader. It checks recovery from a temporary 503 and a dropped transfer, bounded failure on persistent 503, immediate failure on 404, cancellation and timeout. Both Windows development builds passed. The HLS test now checks recovery from a temporary 503 during playlist refresh and segment loading, plus cancellation during a stalled segment.

The `dash_playback` test passed with a standalone macOS reader linked against FFmpeg 6.1.1 with libxml2. After temporary HTTP 503 responses on audio and video fragments, the reader matched the uninterrupted frame counts and timestamp spans. It continued past a missing video fragment and cancelled a stalled initialization request. The local Homebrew FFmpeg 9.0.2 build lacks the DASH demuxer, so the two desktop builds skip this test. Sustained live HLS/DASH sync and recovery remain open.

## 0.2.0 local playback qualification

**Verified for the local fixture set.** [v0.2.30 at e5e7c28](QUALIFICATION.md#local-compatibility-milestone-29-december-2026) passed all 27 checks on each of the six installed packages. The broader parity table tracks coverage beyond this milestone.

Compared the six archived `share/kadrio/ffmpeg-capabilities.json` files from [v0.2.28, commit 0fb64fe](https://github.com/azenkwed/kadrio/actions/runs/52594105187). Basic and Pro have identical `playback_inventory` values on each OS. All 19 local demuxer families and every reader alias are present. Counts include alternative decoder implementations.

| Packages | FFmpeg | Video decoders | Audio decoders | Subtitle decoders | Demuxers outside local scope |
| --- | --- | ---: | ---: | ---: | ---: |
| Windows Basic and Pro | n8.1.4-54-gc9f829d653-20261229 | 301 | 215 | 24 | 349 |
| macOS Basic and Pro | 9.1 | 272 | 238 | 22 | 346 |
| Linux Basic and Pro | 6.1.1-3ubuntu5 | 298 | 213 | 23 | 348 |

All six inventories include the following decoder candidates for the [local fixtures](tests/fixtures/generate_formats.py). The player opens these through the same file action. The Video and Audio menus select angles and soundtracks on multi-stream inputs.

| Local families | Representative decoder paths |
| --- | --- |
| MOV/MP4, Matroska/WebM | H.264, AAC, FFV1, VP9 |
| AVI, NUT, MPEG-PS, MPEG-TS | MPEG-4 Part 2 in AVI/NUT, MPEG-2 video in PS/TS |
| ASF, FLV, Ogg | WMV2/WMA2, FLV video, Theora/Vorbis/Opus |
| AIFF, CAF, WAV | Big-endian PCM in AIFF, little-endian PCM in CAF/WAV |
| AAC, AC-3, E-AC-3, FLAC, MP3, WavPack | Corresponding audio decoders, including six-channel AC-3 and eight-channel FLAC fixtures |
| GIF | Local demuxer present. Animated image playback requires separate evidence. |

The local allowlist limits playback to standalone media files. Devices and formats that can open secondary resources are excluded from this milestone. HLS and DASH use the network path. Decoder entries beyond the fixture set remain unverified. The installed checks below establish the narrower GUI coverage for this build.

The desktop matrix runs [check_playback.py](scripts/check_playback.py) before archiving each edition. The package check requires H.264, MPEG-4 Part 2, VP9, FFV1, AAC, AC-3, E-AC-3, FLAC, Opus, WavPack and both byte orders of signed 16-bit PCM. It reports missing container aliases separately because FFmpeg groups related formats.

The expanded suite checks 12 video inputs for a readable frame after the clock advances. It switches angles and audio tracks through the GUI controller and verifies the new dimensions or language during continued playback. The 13 audio-only cases require an active audio track and clock progress, including six-channel AC-3 and eight-channel FLAC metadata checks. Malformed MP4 and an FFconcat file referencing another local file must raise player errors. Silent fallback is allowed on runners without audio. Physical speaker routing and display accuracy remain open. See [qualification results](QUALIFICATION.md).

## Product target

Kadrio should provide the desktop experience—library, playlist, controls, track selection, subtitles, settings and conversion queue—while relying on FFmpeg’s playback and media capabilities. FFplay is the playback behavior and capability reference; Kadrio playback stays in-process on FFmpeg libraries, and the FFmpeg CLI is the conversion backend. The target capability set is the FFmpeg build actually shipped with each Kadrio release, because FFmpeg features vary by version, platform and build configuration. “Everything FFplay can play” therefore means every relevant input capability exposed by that shipped FFplay/FFmpeg build, with a working Kadrio GUI path and tested output.

FFplay is a small SDL test player and is not the application backend. Kadrio keeps its Qt-facing playback engine in-process on FFmpeg libraries; FFplay is the reference for capability inventories and observable playback behavior. This is the chosen architecture. The remaining gap is to compare each packaged FFmpeg build with Kadrio’s paths and demonstrate coverage; parity has not yet been reached.

## Current capability baseline

The Windows x64 baseline is captured in [windows-x64.json](docs/ffplay-parity/manifests/windows-x64.json): FFmpeg and FFplay n8.1.4-43-gfc652537fd-20261222, from the Windows LGPL shared build used by CI. The manifest contains the full version/configuration, protocols, demuxers, decoders, encoders, muxers and filters output, plus SHA-256 hashes for both executables. Linux and macOS manifests will be generated by the desktop CI matrix and included in each edition package at share/kadrio/ffmpeg-capabilities.json.

## Known gaps in the Windows baseline

The captured FFmpeg build exposes protocols such as RTMP, UDP, SRT and RIST. Kadrio currently accepts local regular files and HTTP(S) media URLs only. HLS and DASH can load nested HTTP(S) resources; other protocols are excluded by the reader allowlist in [reader.c](engine/ffmpeg/reader.c).

The local reader allows MOV/MP4 (including M4A, 3GP, 3G2 and MJ2), Matroska/WebM, AVI, MPEG-TS, MPEG-PS, FLAC, Ogg, MP3, AAC, ASF, WAV, FLV, AIFF, CAF, WavPack, AC-3, E-AC-3, GIF and NUT. Remote inputs add HLS and DASH. Every other demuxer in the Windows manifest is an immediate candidate gap, subject to product scope and a usable GUI path.

The reader reports available decoders dynamically, but playback currently selects one video and one audio stream. It displays supported text subtitles (SubRip, WebVTT, ASS and MOV text) and bitmap subtitles (PGS, DVD and DVB); other subtitle types are not rendered. The Video and Audio menus let users switch streams while playing or paused. The reader caps inputs at 64 streams and skips attached-picture and non-audio/video streams during playback. These are behavior limits even when FFmpeg lists more decoders or demuxers.

## Reading the playback inventory

New capability manifests include a playback_inventory section. It compares demuxer names and aliases with the reader allowlist and groups decoder candidates by media type. Formats outside the local list include remote-only inputs, devices and external subtitles. Keep nested local resources disabled when evaluating new demuxers.

The [format fixtures](tests/fixtures/generate_formats.py) exercise the playback controller with a video sink and simulated audio device. They cover representative codecs, not every combination offered by each demuxer. Device output and packaged GUI checks remain separate.

## Comparison and open work

| Area | FFplay / FFmpeg reference | Kadrio today | Gap / next work | Status |
| --- | --- | --- | --- | --- |
| Playback architecture | FFplay demuxes, decodes, synchronizes and outputs through SDL; FFmpeg libraries provide the media stack. | Qt UI with an in-process C playback engine using FFmpeg libraries. | Architecture decision made: keep playback in-process and use FFplay as the benchmark. Build a capability-by-capability parity suite and verify each packaged platform build. | Decided; parity open |
| Local media and containers | Any demuxer enabled in the particular FFmpeg build. | Common local formats are enabled by the reader; support is gated by a maintained format list and successful stream setup. | Inventory the shipped build’s demuxers and map each to Kadrio open/decode behavior. Add regression media for each supported family and surface clear unsupported-input errors. | Partial |
| Network protocols | Protocols compiled into the FFmpeg build, including the protocols listed by that build’s ffplay -protocols. | HTTP(S)-only URL allowlist; HLS/DASH over HTTP(S) have reader checks. | Compare the shipped protocol list with Kadrio’s allowlist and transport handling. Add protocols deliberately, including cancellation, timeout, reconnect and security behavior; test against local deterministic servers. | Partial |
| Video decoders | Decoders enabled in the shipped FFmpeg build. Decoder availability varies by build and optional libraries. | Decoder discovery is dynamic, but actual packaged decoder coverage is not yet recorded per OS/build. | Save ffmpeg -decoders and ffplay -version output for each release build; map enabled video decoders to playback tests and identify hardware/software fallback behavior. | Unverified |
| Audio decoders and output | Enabled FFmpeg audio decoders plus SDL audio output and FFplay synchronization controls. | Audio is decoded through the in-process engine and sent through Qt/device adapters. | Record decoder inventory and test common and less common codecs, channel layouts, sample rates, device changes, mute/volume, seek and A/V sync on real outputs. | Partial |
| Stream selection | FFplay selects streams and supports stream cycling; behavior depends on input streams. | Kadrio exposes video, audio and subtitle selection. The angles and tracks fixtures cover switching video and audio. | Compare stream-selection behavior for multiple video/audio/subtitle streams, language metadata, default dispositions and changing tracks during playback. | Partial |
| Subtitles, data and attachments | Demuxer/decoder support depends on the input and FFmpeg build; FFplay has subtitle display support. | External and embedded text and bitmap subtitles are in the design; broader data/attachment handling is not established. | Build a fixture matrix for text/bitmap subtitles, timing, styling, forced/default tracks and malformed inputs. Decide which non-A/V streams and attachments should be visible in the GUI. | Partial |
| Seeking, synchronization and playback controls | FFplay has seek, pause, stepping, synchronization and input controls. | Kadrio has GUI controls and deterministic seek/stop tests; device sync is not measured. | Compare seek precision, pause/resume, rate changes, EOF, discontinuities and long playback. Measure screen/audio output together on physical devices; acceptance target is in QUALIFICATION.md. | Partial |
| HDR, pixel formats and video output | FFplay can display formats supported by its build and output path; hardware and display behavior vary. | P010 HDR10 PQ/HLG path and software HDR-to-SDR mapping exist; display accuracy is unverified. | Inventory pixel formats and hardware acceleration per platform. Test SDR/HDR conversion, rotation, color metadata, high bit depth, frame sizes and fallback paths on actual displays. | Partial |
| Discs and unusual inputs | FFplay’s support follows enabled demuxers/protocols; menus and protected-disc workflows are separate concerns. | Unencrypted DVD/Blu-ray folder playback is limited; no menus, seamless branching or decryption. Physical drive behavior is unverified. | Keep these boundaries explicit. Test supported folder layouts and real drives if disc support remains in scope; otherwise record the intended limitation. | Partial |
| Conversion | FFmpeg CLI exposes encoders, muxers, filters and options enabled in the bundled executable. | Pro has a conversion queue and bundled FFmpeg runner; shipped build features differ by platform. | Capture ffmpeg -encoders, -muxers, -filters and configuration for every Pro package. Map UI profiles to tested commands and ensure unsupported choices are not offered. | Partial |
| Packaging and build variation | FFmpeg features depend on version, configure flags and optional external libraries. | Windows, Linux and macOS may ship or link different FFmpeg builds. | Keep a per-platform release capability manifest and license review. Do not infer a feature from another platform’s build. See qualification notes and component inventory. | Open |

## Close-the-gap workflow

1. The desktop CI matrix runs scripts/capture_ffmpeg_capabilities.py for each OS and edition. Keep the generated share/kadrio/ffmpeg-capabilities.json with the release package. It captures ffplay -version and -protocols, plus ffmpeg -version, -protocols, -demuxers, -decoders, -encoders, -muxers and -filters, including configure details and binary hashes.
2. Compare those manifests with Kadrio’s open, playback, stream-selection and conversion paths. Add a row or a linked issue for every capability without a clear path.
3. Add deterministic fixture or integration coverage for each capability Kadrio claims. For network protocols, use controlled local services. For hardware-dependent output, record the device, OS, build and measured result.
4. Mark a row Verified only when the relevant packaged build and tests demonstrate the GUI path. Record a commit or issue and test evidence. Mark explicit product exclusions Out of scope with a reason; do not silently count them as parity.
5. Update this document with each implementation or release qualification. Keep capability manifests with release artifacts so platform drift is visible.

## Status meanings

- **Open:** no implementation or decision is recorded.
- **Partial:** some behavior is implemented, but the stated reference capability is broader or lacks sufficient coverage.
- **Unverified:** implementation exists or is plausible, but evidence is missing for the shipped build.
- **Verified:** tested against the exact release build and the relevant row’s acceptance evidence is recorded.
- **Out of scope:** intentionally excluded by product decision and documented with a reason.

## References

- [FFplay documentation](https://ffmpeg.org/ffplay.html)
- [FFmpeg general documentation and build dependencies](https://ffmpeg.org/general.html)
- [FFmpeg format and protocol documentation](https://ffmpeg.org/ffmpeg-formats.html)
- [Kadrio architecture and intended scope](PLAYER_DESIGN.md)
- [Playback qualification evidence](QUALIFICATION.md)
