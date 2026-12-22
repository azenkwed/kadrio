# Kadrio user guide

Kadrio plays local audio and video. Kadrio Pro also converts video to WebM. The app bundles its Qt and FFmpeg runtime libraries. Keep the extracted application folder together when moving or launching it. Linux still uses the host's standard graphics, audio and system libraries.

## Install and start

1. Download the archive for your operating system and edition from the [latest Desktop workflow](https://github.com/azenkwed/kadrio/actions/workflows/desktop.yml), or download a published version from [Releases](https://github.com/azenkwed/kadrio/releases).
2. Extract both the downloaded artifact and the application archive inside it.
3. Keep the extracted folders in place. The player and its runtime files must stay together.
4. Start Kadrio from the extracted folder.

Windows builds are ZIP archives. macOS and Linux builds are tarballs. macOS builds use an ad hoc signature and are not notarized. Linux archives target Ubuntu 24.04 and require the host graphics and audio system libraries.

## Open and play media

Choose **Media → Open files**, drag local files into the window, or use the system Open shortcut. Choose multiple files to add them to the playlist. **Media → Add files** appends files without interrupting the current item.

Choose **Media → Add folder** or **Add folder** in the playlist to include subfolders. Kadrio appends readable MP4, MKV, WebM, MP3 and WAV files in alphabetical order by path. Hidden entries and symbolic links are skipped. Playback continues while Kadrio scans. If the playlist was empty, press **Play** to start the first file.

The player supports local audio and video that its bundled FFmpeg libraries can decode. Network locations, discs, subtitles and HDR output are not supported.

- Press **Space** to play or pause.
- Drag the timeline to seek. Left and Right move five seconds.
- Press **M** to mute and **F** to enter or leave fullscreen. **Escape** exits fullscreen.
- Use **Audio → Audio track** to choose an available audio stream.
- Choose **View → File details** to inspect file size, duration, format and tracks.
- Choose **View → Playlist** to show the playlist. Select an item to play it. Its options menu can move or remove an item. With the list focused, Up and Down browse, Enter plays, Alt+Up and Alt+Down reorder, and Delete removes an item.

If audio output is unavailable, choose **Play without audio** in the message above the controls. If a file fails to open, choose **Retry** or **Skip** to move to the next item.

## Convert in Kadrio Pro

1. Open a video and choose **Media → Convert**.
2. Choose a video track, an audio track or **No audio**. The dialog lists omitted tracks.
3. Select an unused `.webm` destination and choose **Start**.
4. Hide the dialog to keep using the player. Open it again from **Media** to check progress or cancel.
5. Choose **Play result** after verification to open the output.

Choose **Media → Queue current video** to submit a conversion to the queue. Queued jobs run in submission order and one at a time. Remove jobs that have not started from the conversion dialog. After a failure, retry the job or choose **Start next**.

The WebM profile encodes VP9 video at CRF 32 and optional stereo Opus audio at 128 kb/s. It accepts SDR video up to 8192 × 4320 pixels. Pro verifies the generated WebM before publishing it. The destination filesystem must support hard links. If another file takes the chosen name while encoding, select a new name on that filesystem in **Save as**.

The queue is held in memory. Quit the app to cancel unfinished jobs. Completed conversions remain available in the dialog while Pro is open.

## Troubleshooting

- **No sound** — check the selected output device and volume. Use **Play without audio** to continue silently.
- **A file cannot be played** — choose **Retry** or skip it. The supported formats depend on the bundled decoder libraries.
- **Conversion cannot start** — ensure the destination folder exists, choose a new `.webm` filename, and check available disk space.
- **Conversion fails** — retry or choose **Start next**. The original source is left untouched.
- **macOS blocks the app** — the current development builds are not notarized. Review macOS security settings before opening the downloaded app.
