# Kadrio — Qt and FFmpeg implementation plan

*Play. Convert. Enjoy.*

Build one desktop player in a new repository and ship two editions. **Kadrio** (Basic) plays local media. **Kadrio Pro** adds a video conversion queue. Both editions use the same C playback engine, `libkadrio`. The current milestone includes local playback, pause, seek and stop in both editions. The first demo lets someone drop a movie into a Qt window, hear and see it in sync, seek while paused, then resume without hearing audio from the old position.

Use **C17 and FFmpeg libraries** for playback, **C++20 and Qt 6 Quick/QML** for the interface and device adapters, and a **bundled ffmpeg executable** for Pro jobs. The separate process keeps an encoder crash from taking down the player and lets Pro use FFmpeg filters and muxers without building a second media engine.

Use [ffplay](https://ffmpeg.org/ffplay.html) as a reference player during development. Its SDL window and event loop make it an awkward fit for an embedded Qt surface. Keeping playback inside the app gives Qt direct control of fullscreen, overlays, focus, track menus and the timeline.

## 1. What ships

The first implemented target is a macOS desktop build playing local SDR files in software. Keep Windows and Linux builds in continuous integration from the start. Qualify each platform separately on real audio and video hardware.

| Capability | Kadrio (Basic) | Kadrio Pro |
| --- | --- | --- |
| Open files, drag and drop, playlist, keyboard controls | Yes | Same player |
| Seek, pause, volume, mute, fullscreen, audio track selection | Yes | Same player |
| Inspect duration, codecs, dimensions and track languages | Yes | Same inspector |
| Choose an output profile, queue jobs, cancel, retry and reveal results | Absent | Yes |
| Runtime command line tools | None | Bundled ffmpeg |

Start with MP4 and MKV containing H.264 and AAC, WebM containing VP9 and Opus, and standalone MP3 and WAV. Test these specific combinations. A container extension alone cannot guarantee playback. Both editions display external and embedded text and bitmap subtitles. HTTP/HTTPS media and HLS/DASH references are supported through an HTTP(S)-only protocol allowlist. HDR10 PQ and HLG frames preserve BT.2020 transfer metadata in the native P010 video path. Software playback maps HDR to SDR. Mounted disc folders play in file order. See [qualification notes](QUALIFICATION.md).

**A complete Pro workflow.** While watching a film with two audio tracks, choose **Media → Convert** and select the second track. Review which tracks will be omitted, select the WebM preset and save as `Film-converted.webm`. The movie keeps playing. Switching to another playlist item leaves the job intact. On success, **Play result** opens the new file only when requested. Cancelling leaves the original and the playlist untouched.

**Product names.** Use **Kadrio** and **Kadrio Pro** in the app, installers and release notes. Use `basic` and `pro` for the CMake presets.

## 2. How the modules fit together

Use CMake targets with explicit dependencies and Qt's CMake support for QML packaging. Organize the new project by responsibility. VLC is a design reference and supplies no runtime dependency.

| Proposed path | Responsibility | Allowed dependencies |
| --- | --- | --- |
| `include/media/` | Opaque session handles, track descriptions, errors, commands and output contracts | Standard C types |
| `engine/core/` | Session state, timing, bounded queues and cancellation | Contracts and a small platform layer for threads and clocks |
| `engine/ffmpeg/` | Probe, demux, decode, resample and convert pixels | Contracts and FFmpeg libraries |
| `desktop/qt/` | Player controller, playlist model, audio device and video surface adapters | Qt and public media contracts |
| `desktop/qml/` | Player window, menus, controls, playlist and file details | Qt Quick and the controller models |
| `features/convert/` | Pro screens, profiles, job queue, process runner and output checks | Qt, shared media inspector and bundled tool |
| `app/` | Construct services, connect adapters and register available actions | Only targets selected for the edition |
| `tests/` and `packaging/` | Media fixtures, fake devices, integration tests and package manifests | The targets under test |

**Module boundaries.** The app gives the core a media backend and output adapters at startup. The core asks for a capability through a small interface. Its public headers expose neither Qt nor FFmpeg types. The inspector opens its own input and returns a snapshot of the file identity, duration, stream indices, formats, languages and default tracks. Conversion can reuse this service without referencing a player session. Begin with linked modules. Add a runtime plugin loader only if separately installed backends become a real requirement.

**What crosses the C boundary.** Copy command arguments before returning to Qt. Describe each audio block by sample format, rate, channel layout, frame count and start time. Describe each video frame by dimensions, pixel format, stride, presentation time and duration. Tag both with the session and generation. The receiving adapter holds a reference until it has copied or presented the data, then releases it exactly once.

**Build the editions separately.** Use two clean CMake presets, `basic` and `pro`. Only the Pro preset includes the conversion target and its QML resources, actions, profiles, tests and tool installation. The shared menu renders registered actions so Basic never imports a missing QML module. Installing ffmpeg on the machine cannot enable conversion in Basic. This boundary excludes conversion features from the product even if shared codec libraries contain encoder symbols.

**Dependencies.** Select Qt 6.8 or newer for Qt Multimedia audio and the [image-backed video frame](https://doc.qt.io/qt-6/qvideoframe.html) path. Record exact Qt, FFmpeg and compiler versions, build options and checksums for each release. Use a compatible set of FFmpeg shared libraries for both the player and the [Qt Multimedia backend](https://doc.qt.io/qt-6/qtmultimedia-building-from-source.html). Check the libraries actually loaded from each package on a clean machine.

## 3. Player window and control flow

Give the window a familiar desktop layout. Put **Media**, **Playback**, **Audio**, **Video** and **View** above a resizable video surface. Place elapsed time, the seek bar and duration above the transport buttons. Keep volume on the right and a collapsible playlist beside the video. Audio files show artwork or the filename. In fullscreen, reveal controls on pointer movement or keyboard focus.

Use the platform Open shortcut, Space for play or pause, arrow keys for short seeks, M to mute, F for fullscreen and Escape to leave it. Route menu items, buttons and shortcuts through the same actions. Give controls accessible names and visible focus. Leave text entry shortcuts alone while a field has focus.

### What Qt sends and receives

- **Commands.** The controller submits open, play, pause, seek, select audio, set volume, mute and stop requests. A session worker serializes state changes. Opening a file starts playback by default. A request ID acknowledges receipt. A later event confirms the result.
- **Events.** Report state, media details, available tracks, seekability, position, duration, output changes, end of media and errors. Include session ID, timeline generation and the relevant request ID. Post owned values to the Qt thread. Keep media buffers in bounded queues. Post at most one outstanding frame notification to Qt.
- **Display.** Update the play button from confirmed state. Publish position about ten times per second. During a drag, show the user's target and send one seek on release. Disable seeking on unseekable inputs and show elapsed time alone when duration is unknown.
- **Playlist.** Use stable item IDs even after reordering. Advance once on natural completion. Stop resets the position and keeps the current item selected. A failed open shows the filename, reason and a retry or skip action. Only events from the active session may change the selected row.

### State and teardown rules

An idle player enters **Opening**, then **Playing** when output is ready. In **Paused**, suspend audio output and freeze the timeline. **Seeking** remembers whether to resume or remain paused. Once the last frame and audio sample have played, the session enters **Ended**. An unrecoverable error runs the same cleanup as Stop and ends in **Failed**. Both states accept a new open.

Stop or replacement enters **Stopping** from any active state. Invalidate the old session, interrupt pending reads, wake queue waiters, reset outputs and join workers off the UI thread. Release contexts after their owners finish. Report **Idle** and open the newest pending file. Closing the window follows the same sequence and disconnects UI observers before destroying their targets.

## 4. Playback from file to speakers and screen

### Read and decode

1. **Open and inspect.** A reader owns the [libavformat input](https://ffmpeg.org/doxygen/trunk/group__lavf__decoding.html). Accept local regular files and HTTP/HTTPS media URLs for inspection and playback. Restrict [input protocols](https://ffmpeg.org/ffmpeg-protocols.html) to file or HTTP(S) plus required TLS transports, set a read timeout, and permit nested resources only over HTTP(S) for HLS/DASH. Keep Pro conversion restricted to local files. Select default playable video and audio tracks, excluding attached cover art from motion video. Report missing decoders by track and fail the open if nothing can play.
2. **Preserve time.** Keep original stream time bases internally. Convert presentation timestamps to signed 64-bit microseconds relative to one shared media origin. Preserve track offsets. Distinguish an unknown time from zero. Use adjacent timestamps for variable frame rates and fall back to sample counts or estimated frame durations only when timestamps are missing.
3. **Bound memory.** Feed separate audio and video packet queues. Start with a combined 16 MiB packet budget, three decoded video frames and 250 ms of decoded audio. Tune with measurements. Limit decoded dimensions before allocating buffers. Block producers when full and wake them on seek or stop. Handle control messages independently of queue capacity so Stop still works while paused.
4. **Decode.** Give each active stream one worker that owns its codec context. Follow the [libavcodec send and receive contract](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html). A packet can yield several frames or none. Drain available frames before retrying an unaccepted packet. Move or retain a reference across every queue boundary and release it on consumption, drop or flush.

### Present and synchronize

**Audio drives the clock.** Negotiate a supported device format and use [libswresample](https://ffmpeg.org/doxygen/trunk/group__lswr.html) to produce interleaved audio samples. Feed a bounded ring buffer consumed through [QAudioSink](https://doc.qt.io/qt-6/qaudiosink.html). Keep disk reads, allocation and decoding out of the audio delivery path. Anchor media time to the first sample and advance by processed audio duration, accounting for device latency once. Verify the estimate with a clip containing simultaneous flashes and clicks.

**Video follows the clock.** Try the platform hardware decoder for HD video and retry in software on failure. Download hardware surfaces on the worker. For compatible square-pixel SDR video, retain read-only YUV420P, NV12 or P010 planes through presentation. The queue and Qt release each retained frame when it is dropped or no longer displayed. Use [libswscale](https://ffmpeg.org/doxygen/trunk/group__libsws.html) and an owned RGBA copy for software rendering, rotation, aspect correction and other formats. Send due frames to the [QVideoSink](https://doc.qt.io/qt-6/qvideosink.html) exposed by QML [VideoOutput](https://doc.qt.io/qt-6/qml-qtmultimedia-videooutput.html) on its owning thread. Hold early frames and drop a late frame only when a newer frame is already due.

Use a monotonic clock anchored to media time for video without an audio track and any remaining video after audio ends. On audio starvation, freeze the clock, refill and re-anchor before resuming. If the device disappears, pause and offer the new default device or explicit silent playback.

### Subtitles

Apply the subtitle delay to the media clock without changing playback or export timestamps. Render ASS events with libass using the original script header and embedded fonts. Decode bitmap displays with FFmpeg, retain compressed indexed rectangles and place each display relative to the fitted video. A clear command or the next display replaces the previous one.

Read a selected text stream on a separate worker using the same local input restrictions as playback. Embedded cues use the shared media origin. External cues use time zero. Limit file and cue sizes, discard obsolete loads when the item changes and render plain text over either video surface. Keep display styling independent of the decoder. Match cues from their inclusive start to their exclusive end, including overlapping cues and backward seeks while paused.

### Seek, switch tracks and finish

Follow the queue serials and clock correction in [ffplay.c](https://ffmpeg.org/doxygen/trunk/ffplay_8c_source.html). Increment a generation number for each seek or audio track change. Reject older packets, frames and pending UI updates. Have the reader seek to a preceding keyframe, reset decoder and resampler state on their owner threads, discard queued device audio and decode forward. Trim audio before the target, show the corresponding video frame and re-anchor the clock. A paused seek displays one frame in silence. If seeks overlap, only the newest target wins.

To switch audio, open the selected decoder and run this sequence at the current position. If the track cannot open, keep the old one and report the failure.

At natural end of input, drain delayed decoder frames, the resampler and both outputs before reporting completion. Explicit stop discards pending media immediately. This distinction prevents a truncated ending and keeps Stop responsive.

## 5. Pro conversion jobs

### Profiles and track selection

Show a source summary, input track selectors, profile, destination and final output summary before enabling **Export**. Default to the playing item's selected tracks when opening from the player. Otherwise use the file defaults. Require a real video stream for video profiles. Permit silent video. List omitted streams, including subtitles and attachments, before submission.

| Starting profile | Output rules | Availability |
| --- | --- | --- |
| MP4 for sharing | H.264, 8-bit 4:2:0, optional AAC stereo at 160 kb/s, fast start | Enable with a tested H.264 encoder, AAC when needed and MP4 muxer |
| WebM | VP9 with optional Opus stereo at 128 kb/s | Require VP9, Opus when needed and WebM muxer |
| Copy to MKV | Copy selected compatible audio and video packets without re-encoding | Require Matroska muxer and compatible streams |
| Extract audio | One selected track encoded as stereo MP3 at 192 kb/s | Require an available audio decoder, MP3 encoder and muxer |
| Export subtitles | Text to SRT; bitmap subtitles to SUP | Require a supported text or PGS source and matching muxer |

Keep typed profiles owned by the Pro module. Each declares its container, extension, encoders, supported inputs and filters. Probe the bundled tool's encoders and muxers before showing a profile. Store quality settings per encoder because constant rate factor (CRF) scales differ. Use libvpx-vp9 at CRF 32 with no bitrate target. Use libx264 at CRF 23 and the medium preset for MP4 when available, or a tested H.264 encoder with an explicit bitrate. Preserve source timing, aspect ratio and size, padding to even dimensions where required. Reject unsupported HDR conversions until tone mapping is specified.

Test real sample encodes against the packaged tool. A listed encoder can still fail on the target machine. Explain unavailable profiles and allow another selection. Never silently change format, track or quality. Require at least one working video re-encode profile in every Pro release. See the [FFmpeg encoder reference](https://ffmpeg.org/ffmpeg-codecs.html).

### From queue to finished file

1. **Snapshot.** Save the job ID, source path and file identity, selected stream indices, profile version and resolved settings, destination and estimated duration. Execute one job at a time in submission order. A retry creates a new attempt. Recheck the source and selections before launch.
2. **Protect files.** Reject an input used as its own destination, any existing target and names reserved by other jobs. Encode in a private directory under the system temporary folder with the correct extension and FFmpeg's no-overwrite option. Never encode directly over a user file.
3. **Run.** Use asynchronous [QProcess](https://doc.qt.io/qt-6/qprocess.html) with the absolute path of the bundled executable and separate arguments. Build [explicit stream mappings](https://ffmpeg.org/ffmpeg.html#Stream-selection) from validated indices. Accept no shell command or free-form flags. Keep the job independent of the playback clock, decoder and playlist.
4. **Report.** Parse [FFmpeg progress](https://ffmpeg.org/ffmpeg.html) from standard output using `-progress pipe:1`. Buffer incomplete lines, consume records ending in `progress` and bound the diagnostic tail from standard error. Divide valid `out_time_us` by the expected duration in microseconds. Cap the display at 99% and show elapsed time alone for unknown durations. A final progress record alone cannot prove success.
5. **Verify and publish.** After a normal exit with status zero, reopen the temporary file through the inspector. Check container, streams, codecs, plausible duration and a decodable sample. Copy the verified result in the background to a unique partial file in the destination folder. Rename it atomically without replacing an existing target. Mark success and show 100% only after publication. On transfer failure, keep the verified local file and offer another destination.
6. **Cancel or recover.** Remove queued jobs immediately. For an active job, mark cancellation first, request a graceful quit over the process's private input, then force termination after a proposed three-second timeout. Wait for exit asynchronously and remove only the job's temporary files. Cancellation before publication wins even when the tool returns zero. On disk or encoder failure, preserve the original, explain the error and offer retry.

Keep a small local journal of active jobs, queued jobs and owned temporary paths. After a crash or **Save queue and quit**, clean only the recorded temporary directory after verifying its location, then place the interrupted job at the front of the queue. Recheck its source identity and stream selections before restarting it from the beginning. Closing the conversion panel alone leaves jobs running.

## 6. Implementation order and acceptance tests

Each milestone should produce something a developer can run and inspect. Use CTest for the native engine, Qt Test for controllers and Qt Quick Test for UI interactions. Supply deterministic clocks and fake sinks for timing tests. Keep a small set of generated or redistributable fixtures with expected stream metadata. Use [ffprobe](https://ffmpeg.org/ffprobe.html) to check output streams and duration outside the app in CI and compare troublesome playback with ffplay.

| Milestone | Build next | Ready to move on when |
| --- | --- | --- |
| 1. Empty project | Both CMake presets, separate install trees, player shell and fake session | Both launch and play the local A/V fixture. Basic builds with the entire conversion directory absent. |
| 2. First file | Inspector, real reader, one audio and one video decoder, fake sinks | A short MP4 yields the expected tracks, ordered frame timestamps and complete final samples. A corrupt file fails cleanly. |
| 3. First player | Qt audio and video adapters, clock, pause, seek and stop | The opening demo works. A paused seek stays silent. Rapid seeks never show an old frame afterward. |
| 4. Basic release | Playlist, audio selection, file details, keyboard access and packaging | Audio-only, silent, rotated, variable-rate and multi-track fixtures work. Basic plays on a machine without command line tools. |
| 5. First conversion | One verified WebM profile, process runner, progress, cancellation and safe publication | A movie with two audio tracks retains its video and only the selected audio track. Cancelling halfway or exhausting disk space leaves no final output. |
| 6. Pro release | Remaining supported profiles, serial queue, retry and recovery | Playback survives a worker crash. A file created at the destination during encoding remains intact. Every enabled profile passes a full decode of its test output. |

**Performance targets.** Record the reference machine, OS, build and test clip. During ten minutes of 1080p30 playback, target an absolute audio/video offset of at most 50 ms for 95% of measured flash and click pairs after startup. Repeat during one conversion. If playback suffers, cap encoder threads and retest. Run 100 open, seek and stop cycles under memory and thread sanitizers in separate builds. Check for deadlocks, leaks, stale output and unbounded queue growth.

**Packaging checks.** Inspect the installed file list and actions in both editions. Basic must contain no converter UI, profiles, runner or ffmpeg executable. Pro must still play if its tool is missing and explain how to repair conversion. Test paths containing spaces, non-ASCII characters and leading dashes.

**Distribution.** Verify availability of the Kadrio name before public release. Review the exact [FFmpeg build and linked codecs](https://ffmpeg.org/legal.html) and [Qt modules and license terms](https://www.qt.io/development/open-source-lgpl-obligations). Record the resulting notices and source obligations for each package. Decide the distribution model before committing to an encoder such as libx264.

## 7. Where to look in VLC

These paths refer to the [VLC checkout at d629d48f2b](https://github.com/videolan/vlc/tree/d629d48f2b91a49cbdd74395f6cbb3ffb96bf08c). Use them to study responsibilities and edge cases. Implement the new components independently.

| VLC reference | Design lesson |
| --- | --- |
| `include/vlc_player.h` and `src/player/player.c` | Separate the playback request from the later state notification. Keep blocking teardown off the interface thread. |
| `modules/gui/qt/player/player_controller.cpp` and `modules/gui/qt/player/qml/PlayerView.qml` | Forward engine events to a Qt controller and bind the view to its properties. |
| `modules/demux/avformat/demux.c` and `modules/codec/avcodec/video.c` | Give container reading, seeking and frame decoding separate owners. |
| `doc/clock.md` and `src/clock/clock.c` | Use audio as the usual local playback clock and keep media timestamps independent of wall time. |
| `src/modules/modules.c` and `meson_options.txt` | Select implementations by capability and make optional features explicit at build time. |
| `modules/gui/qt/dialogs/sout/convert.cpp` and `modules/gui/qt/dialogs/dialogs_provider.cpp` | Keep the profile and destination workflow. VLC's Qt path clears and repopulates the playlist here. Pro instead submits an independent job. |
| `modules/stream_out/transcode/transcode.c` | Decide separately which streams to copy, encode or omit. Delegate the actual pipeline to the Pro worker. |
| `test/src/player/seeks.c` and `test/src/player/lifecycle.c` | Exercise rapid requests, replacement and teardown with controllable media before relying on manual playback. |
