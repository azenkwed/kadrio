# FFplay and FFmpeg GUI parity tracker

**Purpose:** track the remaining work to make Kadrio a polished desktop GUI over FFplay for playback and FFmpeg for conversion.

**Baseline reviewed:** 2026-12-25, repository commit 4061f4c. Keep this file current with every parity change; record the commit, platform and test evidence in the relevant row.

## Product target

Kadrio should provide the desktop experience—library, playlist, controls, track selection, subtitles, settings and conversion queue—while relying on FFmpeg’s playback and media capabilities. FFplay is the playback reference and candidate playback backend; FFmpeg is the conversion backend. The target capability set is the FFmpeg build actually shipped with each Kadrio release, because FFmpeg features vary by version, platform and build configuration. “Everything FFplay can play” therefore means every relevant input capability exposed by that shipped FFplay/FFmpeg build, with a working Kadrio GUI path and tested output.

FFplay is itself a small SDL test player. Kadrio’s design currently uses a custom Qt-facing engine built on FFmpeg libraries instead of presenting FFplay directly. That is a product and architecture gap to resolve: either launch/control FFplay as the playback backend, or retain the in-process engine and prove equivalent support against the packaged FFplay capability inventory. This tracker does not claim that parity has been reached.

## Comparison and open work

| Area | FFplay / FFmpeg reference | Kadrio today | Gap / next work | Status |
| --- | --- | --- | --- | --- |
| Playback architecture | FFplay demuxes, decodes, synchronizes and outputs through SDL; FFmpeg libraries provide the media stack. | Qt UI with an in-process C playback engine using FFmpeg libraries; not an FFplay process frontend. | Decide and document the backend boundary. If FFplay is the backend, prototype process lifecycle, controls, track selection, subtitles, video surface, errors and platform packaging. If the in-process engine remains, treat FFplay as the benchmark and build a capability-by-capability parity suite. | Open — architecture mismatch |
| Local media and containers | Any demuxer enabled in the particular FFmpeg build. | Common local formats are enabled by the reader; support is gated by a maintained format list and successful stream setup. | Inventory the shipped build’s demuxers and map each to Kadrio open/decode behavior. Add regression media for each supported family and surface clear unsupported-input errors. | Partial |
| Network protocols | Protocols compiled into the FFmpeg build, including the protocols listed by that build’s ffplay -protocols. | HTTP(S)-only URL allowlist; HLS/DASH over HTTP(S) have reader checks. | Compare the shipped protocol list with Kadrio’s allowlist and transport handling. Add protocols deliberately, including cancellation, timeout, reconnect and security behavior; test against local deterministic servers. | Partial |
| Video decoders | Decoders enabled in the shipped FFmpeg build. Decoder availability varies by build and optional libraries. | Decoder discovery is dynamic, but actual packaged decoder coverage is not yet recorded per OS/build. | Save ffmpeg -decoders and ffplay -version output for each release build; map enabled video decoders to playback tests and identify hardware/software fallback behavior. | Unverified |
| Audio decoders and output | Enabled FFmpeg audio decoders plus SDL audio output and FFplay synchronization controls. | Audio is decoded through the in-process engine and sent through Qt/device adapters. | Record decoder inventory and test common and less common codecs, channel layouts, sample rates, device changes, mute/volume, seek and A/V sync on real outputs. | Partial |
| Stream selection | FFplay selects streams and supports stream cycling; behavior depends on input streams. | Kadrio exposes track selection for supported audio/subtitle tracks. | Compare stream-selection behavior for multiple video/audio/subtitle streams, language metadata, default dispositions and changing tracks during playback. | Partial |
| Subtitles, data and attachments | Demuxer/decoder support depends on the input and FFmpeg build; FFplay has subtitle display support. | External and embedded text and bitmap subtitles are in the design; broader data/attachment handling is not established. | Build a fixture matrix for text/bitmap subtitles, timing, styling, forced/default tracks and malformed inputs. Decide which non-A/V streams and attachments should be visible in the GUI. | Partial |
| Seeking, synchronization and playback controls | FFplay has seek, pause, stepping, synchronization and input controls. | Kadrio has GUI controls and deterministic seek/stop tests; device sync is not measured. | Compare seek precision, pause/resume, rate changes, EOF, discontinuities and long playback. Measure screen/audio output together on physical devices; acceptance target is in QUALIFICATION.md. | Partial |
| HDR, pixel formats and video output | FFplay can display formats supported by its build and output path; hardware and display behavior vary. | P010 HDR10 PQ/HLG path and software HDR-to-SDR mapping exist; display accuracy is unverified. | Inventory pixel formats and hardware acceleration per platform. Test SDR/HDR conversion, rotation, color metadata, high bit depth, frame sizes and fallback paths on actual displays. | Partial |
| Discs and unusual inputs | FFplay’s support follows enabled demuxers/protocols; menus and protected-disc workflows are separate concerns. | Unencrypted DVD/Blu-ray folder playback is limited; no menus, seamless branching or decryption. Physical drive behavior is unverified. | Keep these boundaries explicit. Test supported folder layouts and real drives if disc support remains in scope; otherwise record the intended limitation. | Partial |
| Conversion | FFmpeg CLI exposes encoders, muxers, filters and options enabled in the bundled executable. | Pro has a conversion queue and bundled FFmpeg runner; shipped build features differ by platform. | Capture ffmpeg -encoders, -muxers, -filters and configuration for every Pro package. Map UI profiles to tested commands and ensure unsupported choices are not offered. | Partial |
| Packaging and build variation | FFmpeg features depend on version, configure flags and optional external libraries. | Windows, Linux and macOS may ship or link different FFmpeg builds. | Keep a per-platform release capability manifest and license review. Do not infer a feature from another platform’s build. See qualification notes and component inventory. | Open |

## Close-the-gap workflow

1. For each release candidate, archive the exact ffplay -version, ffplay -protocols, ffmpeg -demuxers, ffmpeg -decoders, ffmpeg -encoders, ffmpeg -muxers and ffmpeg -filters output for every packaged platform. Include the FFmpeg configure line and binary version.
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
