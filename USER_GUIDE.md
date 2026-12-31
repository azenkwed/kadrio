# Kadrio user guide

**Kadrio** and **Kadrio Pro** play local audio and video. **Pro** also exports video, audio and subtitles while you keep watching.

[Install](#install-and-start) · [Formats](#supported-media) · [Playback](#open-and-play-media) · [Subtitles](#subtitles) · [Playlists](#playlists) · [Shortcuts](#keyboard-shortcuts) · [Conversion](#convert-in-kadrio-pro) · [Help](#troubleshooting)

## Install and start

1. Download your edition and operating system from [Releases](https://github.com/azenkwed/kadrio/releases) or a successful [Desktop build](https://github.com/azenkwed/kadrio/actions/workflows/desktop.yml).
2. Extract the application archive. For a GitHub Actions artifact, unpack the outer ZIP first.
3. Launch the app below. Keep its libraries, plugins and other files together when moving it.

Release filenames include the operating system, version and edition, such as `kadrio-Windows-v0.1.15-basic.zip`. Windows uses ZIP archives. macOS and Linux use tar.gz archives.

| System | Basic | Pro | Package notes |
| --- | --- | --- | --- |
| Windows | `Kadrio.exe` | `Kadrio Pro.exe` | Extract the ZIP before launching |
| macOS | `Kadrio.app` | `Kadrio Pro.app` | Development builds are ad hoc signed and not notarized |
| Linux | `bin/Kadrio` | `bin/Kadrio Pro` | Targets Ubuntu 24.04 and uses system graphics and audio libraries |

**First run** — Drag [the sample video](tests/fixtures/av.mp4) into the window to check picture and sound. **Media → Play demo** shows a 90-second animated scene without a media file.

## Supported media

The **Media files** filter and **Add folder** recognize MP4, M4V, MOV, MKV, MKA, WebM, M4A, 3GP, 3G2, AVI, TS, MTS, M2TS, MPG, MPEG, MP3, WAV, FLAC, OGG, OGA, OPUS, AAC, ASF and WMV. For other compatible files, select **All files** in the Open dialog or drag them into the window.

| Format | Extension | Example video | Example audio | Folder scan |
| --- | --- | --- | --- | --- |
| MP4 and related containers | `.mp4`, `.m4v`, `.mov`, `.m4a`, `.3gp`, `.3g2` | H.264 | AAC | Yes |
| Matroska | `.mkv`, `.mka` | H.264 | AAC | Yes |
| WebM | `.webm` | VP9 | Opus | Yes |
| AVI | `.avi` | MPEG-4 Part 2 | MP3 | Yes |
| MPEG stream | `.ts`, `.mts`, `.m2ts`, `.mpg`, `.mpeg` | H.264 | AAC | Yes |
| MP3 | `.mp3` | — | MP3 | Yes |
| WAV | `.wav` | — | PCM | Yes |
| Audio | `.flac`, `.ogg`, `.oga`, `.opus`, `.aac` | — | FLAC, Vorbis, Opus or AAC | Yes |
| Windows Media | `.asf`, `.wmv` | WMV | WMA | Yes |

The Windows reader decoded these examples and MKV samples with HEVC/FLAC, VP8/Vorbis, AV1/Opus and MPEG-4 Part 2/AAC. Playback depends on the tracks inside each file and the decoders in your build. A FLAC track in MKV can play even though standalone `.flac` files are unsupported.

- **Video** — Hardware and software decoding, including silent video, variable frame rates, quarter-turn rotation and non-square pixels. HDR10 (PQ) and HLG output use the native GPU video path and require HDR enabled in the operating system.
- **Audio** — Audio-only files, selectable tracks and output devices. Kadrio supports mono and stereo, plus optional 5.1 or 7.1 output on compatible devices.
- **Network** — Open HTTP/HTTPS media, including unencrypted HLS and DASH streams when supported by the installed FFmpeg libraries. Referenced resources must use HTTP/HTTPS. URLs with embedded credentials are blocked.
- **Limits** — Software playback maps PQ and HLG to SDR. When available, it uses HDR10+ MaxSCL or Dolby Vision source peak data for compatible base layers. Full dynamic metadata rendering and Dolby Vision reshaping are unavailable. Pro can encode PQ and HLG as 10-bit VP9 WebM or copy streams to MKV. WebM does not preserve dynamic metadata.

Choose **Media → Open disc folder** and select a mounted, unencrypted disc or its VIDEO_TS or BDMV folder. Kadrio queues DVD title parts (skipping menu VOBs) or Blu-ray M2TS clips in filename order. Chapters, menus, seamless branching and decryption are unavailable.

## Open and play media

Choose **Media → Open network stream** to enter an HTTP/HTTPS media URL or HLS/DASH playlist URL. The player remembers it in recent files. Referenced resources must also use HTTP/HTTPS. Pro conversion is limited to local files.

The player retries temporary HTTP 502, 503 and 504 responses. If a download stops early, it can resume when the server supports byte ranges. A stalled network operation times out after about 15 seconds. Opening a playlist can involve several requests, so the total wait can be longer. If a live stream stops, reopen it to join the current broadcast.

| Goal | Action |
| --- | --- |
| Play files now | Choose **Media → Open files** or drop files into the window. Playback starts with the first new item. |
| Go to a precise time | Press **Ctrl+G**, enter a time such as **12:34** or **1:23:45.678**, then press Enter. Paused playback stays paused. |
| Pause or resume | Click the video, use the play button or press **Space**. |
| Jump to a scene | Click the timeline or drag and release. The time updates immediately. If loading takes a moment, “Seeking to…” shows the destination. Paused jumps stay silent. |
| Preview a scene | Hover over the timeline of a local video. Hold the pointer still briefly to see a thumbnail from the selected video track at that time. |
| Jump to a chapter | Choose **Playback → Chapters** and select a title or timestamp. The menu lists up to 512 embedded chapters on seekable media, including MP4 and MKV. |
| Repeat a section | Under **Playback → A–B repeat**, choose **Set start A**, move forward, then choose **Set end B**. The player returns to A. If paused, press Play to begin repeating. Choose **Clear A–B repeat** to continue normally. Stopping, changing files or seeking outside the active range also clears it. |
| Stop | Choose **Playback → Stop**. The position resets and the item stays selected. |
| Set a sleep timer | Choose **Playback → Sleep timer** for 15, 30, 45, 60, 90 or 120 minutes. The countdown continues across files and pauses. At expiry, playback pauses. Select **Off** to cancel. |
| Change framing | **Video → Aspect ratio** offers Original, 16:9, 4:3, Fill and Stretch. Fill crops the edges to cover the window. Stretch fits the whole picture to the window and can distort it. A new file restores Original. |
| Zoom and pan | Choose **Video → Zoom in** (**Ctrl+=**) or **Zoom out** (**Ctrl+−**) to adjust the picture from 100% to 400% in 25-point steps. Drag the enlarged video to pan. **Video → Reset zoom** (**Ctrl+0**) centres the picture at 100%. Changing files resets zoom and pan. |
| Change video angle | Choose **Video → Video track**. The menu shows language, codec, resolution and the default track. Switching preserves your position and pause state. |
| Change language | Choose **Audio → Audio track**. Switching tracks keeps your position. |
| Set preferred languages | In **Preferences → Playback**, choose audio and subtitle languages independently. They apply the next time you open media. If no playable track matches, Kadrio uses the file’s default audio and looks for a same-name subtitle file. |
| Seek with the mouse wheel | Enable **Preferences → Playback → Use mouse wheel to seek by 5 seconds**. Scroll up to move forward or down to move back. Volume and mute stay unchanged. |
| Adjust sound | Scroll up or down over the player to change volume by 5 percentage points per notch. The percentage appears briefly in the upper right. The wheel and slider both unmute playback and cover 0% to 200%. The center mark is 100% (original level). Boosting above 100% can cause distortion on loud peaks. |
| Watch fullscreen | Double-click the video or press **F**. The playlist closes when fullscreen starts. Move the mouse to show the controls for one second. Press **Tab** to reach the timeline or **Shift+Tab** to reach the fullscreen button when the controls are hidden. They stay visible while a control has keyboard focus. Press **Esc** to exit. |
| Inspect a file | Open **View → File details** for the path, size, duration, format, codecs, resolution, languages and selected tracks. |

## Hardware decoding

Both editions try hardware decoding by default for videos at least 1280 × 720. Kadrio uses D3D11VA on Windows, VideoToolbox on macOS and VA-API or CUDA on Linux when the driver and video format support them. Smaller videos use software decoding.

Open **View → File details** to see which decoder is in use. In **View → Preferences**, turn off **Use hardware decoding for HD video** if a driver causes problems. Kadrio retries in software if hardware decoding fails and remembers your preference. Changing the setting keeps the current playback position and pause state.

## Audio output and sync

Open **Audio → Output device and sync** or press **Ctrl+Shift+A**, including in fullscreen. Kadrio remembers your output, volume, mute setting, delay, equalizer and surround preference across restarts. Enable **Use surround output when available** to request 5.1 or 7.1 channels from devices that support them. Otherwise, Kadrio uses stereo or mono. Adjust bass, mid and treble from −12 to +12 dB in the same dialog; changes restart the current local decode at the current position.

- **System default** follows changes to your computer’s audio output. Pick a specific device to keep using it even if the default changes.
- If the selected output disappears, playback pauses. When it returns, Kadrio resumes at the same position if you were playing. A paused video stays paused. You can also choose another device or select **Play without audio**. Silent playback continues until you select an output or open another file.
- **Audio delay** adjusts sound for videos. If you hear a word before the speaker’s lips move, try **100 ms**. If you hear it too late, try **−100 ms**. Use the arrows for 50 ms steps or type a value from −5000 to 5000 and press **Enter**. **Reset** restores zero delay. Audio-only files and Pro exports are unaffected.

### Video shortcuts

Right-click a video, including in fullscreen, to play or pause, save a bookmark, browse bookmarks, or save a screenshot. The **Speed**, **Audio track** and **Subtitles** submenus let you change playback settings. The same menu opens the playlist, picture-in-picture, fullscreen and file details.

In Pro, **Create meme clip** opens the editor at the moment you right-clicked, even if playback continued while the menu was open. This option is available for local SDR videos at least two seconds long.

## Bookmarks

While playing or pausing a local file, press **Ctrl+B** or choose **Media → Bookmark this moment**. You can also right-click the video and choose **Bookmark this moment**. Kadrio saves the position where you right-clicked, even if playback continues while you choose the command. A gold mark appears above the timeline.

Click the bookmark icon beside the playlist icon, press **Ctrl+Shift+B** or choose **Media → Show bookmarks**. Switch between **Playlist** and **Bookmarks** using the tabs at the top of the side panel. Select a bookmark to jump to it while keeping the list open. Use the pencil to name a moment and the trash icon to delete it. Bookmarks survive clearing playback history and reopening Kadrio. They’re linked to the file’s path, so moving or renaming the file changes which bookmarks appear.

## Subtitles

Open a video first. Both editions display one subtitle track at a time.

| To use | What to do |
| --- | --- |
| A matching file | Put `Movie.srt`, `Movie.vtt`, `Movie.ass` or `Movie.sup` next to `Movie.mp4` before opening it. Kadrio checks in that order. |
| A different file | Drop a subtitle file onto the video or choose **Video → Subtitles → Open subtitles**. For a local video, the picker starts in the video’s folder. |
| Forced subtitles | **Automatic** checks for a matching subtitle file first, then looks for an embedded forced track in the audio language. If the audio language is unknown, it uses the interface language. Choosing a specific subtitle language favours full dialogue over forced captions. |
| An embedded track | Choose the track under **Video → Subtitles**. Loading may take a moment for a large movie. |
| No captions | Press **V** to hide them. Press it again to restore the current track. |

Press **Ctrl+Shift+T** or choose **Video → Subtitles → Subtitle timing and style**. Positive delay shows captions later and negative delay shows them earlier. Use 100 ms steps or enter an exact value up to 60 seconds in either direction. The change is visible while paused and resets when you switch videos.

- **Plain text** includes UTF-8 SubRip, WebVTT and MP4 timed text. Choose 50–200% size and white text on a dark background or white or yellow text with a black outline. Kadrio remembers these choices.
- **ASS** uses libass to render the original fonts, colors, positioning, drawings and animation. Missing fonts use a system substitute.
- **Bitmap subtitles** include external PGS (.sup) files and embedded PGS, DVD and DVB tracks when the decoder is available. These images and ASS tracks keep their authored appearance.

Pro omits subtitles from WebM exports.

## Playback controls

Use the **Playback** menu in either edition. These controls apply to the current session and leave Pro exports unchanged.

- **Speed** adjusts playback from 0.5× to 2× in 0.25× steps. Audio pitch changes with speed. Subtitles follow the video. Press **=** to return to normal speed.
- **Previous frame** and **Next frame** pause the video and move silently to an adjacent frame. Kadrio uses actual frame timestamps, so steps can vary in length. Press **Space** to resume.
- **Repeat → Current item** restarts the item when it ends. You can still skip to another item. **All items** wraps around the queue. **Off** stops at the end.
- **Shuffle** plays each queue entry once in a randomized order with the current item first. **Previous item** retraces that order. Repeat All loops through the same order. The visible queue and saved playlists keep their original order.
- **Previous item** and **Next item** move through the playlist. Use the center transport buttons or **Playback → Previous item / Next item**; the keyboard shortcuts are **Ctrl+←** and **Ctrl+→**.

## Sharpen video

Choose **Video → Sharpen video** to bring out edges in SDR video at any display size. To compare, pause on a detailed frame and toggle the setting. The check mark indicates that sharpening is active. It starts off and is unavailable with software rendering or HDR. If rendering stays slow, Kadrio turns off the effect for the current item. Select it again to retry.

## Playback statistics

Open **View → Playback statistics** (Ctrl+J) during playback. Compare the playback position with the last video timestamp and check how many video frames and milliseconds of audio are queued. **Copy diagnostics** copies these readings without the file path or URL.

The source average comes from the file. **Video delivered** counts frames handed to the video output per second. **Skipped video frames** counts older frames discarded when several were due together. **Combined file reads** totals the audio and video readers, including overlapping reads. It can drop to zero while buffered data plays. The frame time difference compares timestamps with the playback clock. It does not measure physical display or speaker latency. Seeking resets the counters.

For local files and mounted drives, Kadrio retries a stalled video queue when audio keeps advancing. It can reopen the file twice per item, switching to software decoding on the second attempt if hardware decoding is active. A black picture alone does not trigger a retry.

## History and preferences

Open **View → Preferences** (`Ctrl+,`). Choose **Apply** to save and keep editing or **OK** to save and close. **Cancel** discards changes since the last Apply. **Restore section defaults** resets only the current section for review.

**Save locations.** Both editions start screenshots in Pictures. Select **Browse…** beside Screenshots to use another folder. In Pro, set **Default export folder** once or choose separate folders for Video, Audio, Animated GIFs, MP4 meme clips and Subtitles. Scroll down for the full list. MP4 meme clips follow Video unless you override them. **Reset** restores inheritance. The initial export location is **Beside source**.

For example, to keep GIFs from a network drive on your computer, select **Browse…** beside **Animated GIFs**, choose a local folder and click **Apply**. Changing the destination when saving an individual file leaves your defaults intact. Jobs already queued keep their destinations.

**Preferences → Appearance → Language** changes the interface without stopping playback. Kadrio remembers your choice. **System default** follows your preferred system language at launch and uses English (International) if it is unsupported. You can also choose English (International), Spanish, French, German, Mandarin (Simplified Chinese), Cantonese (Hong Kong Traditional Chinese), Japanese, Portuguese (Portugal), Italian, Russian or Dutch. Audio and subtitle preferences are independent.

Under **Preferences → Appearance → Theme**, choose **Kadrio Dark** (the default), **Kadrio Light**, **Follow system appearance**, **Midnight Black**, **Ocean Blue** or **High Contrast**. The player previews your choice immediately. **Apply** saves it and **Cancel** restores your last saved theme. System mode follows changes reported by the operating system and uses Dark if no preference is available. The theme leaves video, subtitles and exported clips unchanged.

Under **Preferences → Appearance → Interface scale**, use **−** and **+** or the up and down arrow keys to preview sizes from 75% to 200% in steps of 5%. **Apply** saves the size, **Cancel** restores it and **Restore section defaults** resets Appearance to 100% with the default theme and language. Smaller windows and dialogs limit enlargement to keep controls in reach. Enlarge the window to make more room. Video zoom remains independent.

**Midnight Black** pairs black surfaces with warm orange controls. **Ocean Blue** uses navy panels and turquoise controls. **High Contrast** uses white text, yellow accents and opaque black playback controls.

**Playback** contains hardware decoding and links to audio, picture and subtitle controls.

**Meme clips** in Pro sets the format, crop shape, duration (2–10 seconds), quality and MP4 audio for new clips. GIFs are always silent. Editing a queued clip retains its saved settings.

Choose **Media → Open recent** to reopen one of the last ten files. Unfinished files resume where you left off, even when opened from a different playlist. **Stop** or finishing the file clears its saved position. If the file duration has changed, playback starts at the beginning.

Open **View → Preferences** to manage recent files and resume positions separately. Turning off either option clears the corresponding records. **Clear recent files and resume positions** removes both histories while keeping your saved playlists and audio settings. Basic and Pro store settings and file paths separately on this computer.

Choose **View → Picture-in-picture** to keep a compact, always-on-top video window visible while you use other applications. It follows the active video and hides when you close the PiP window.

Choose **Video → Picture controls** to adjust brightness, contrast and saturation from 0% to 200%. The default is 100%. Settings persist between launches and are applied in software, which can increase CPU use.

## Playlists

Drag the left edge of the Playlist or Bookmarks panel to resize it. It can grow from the usual 320 pixels to 640 pixels when the window has enough space. You can also **Tab** to the divider and press **Left** to widen the panel or **Right** to narrow it in 20-pixel steps. Press **Enter** or double-click the divider to restore the default width.

To play consecutive episodes, enable **Preferences → Playback → Queue following episodes from the same folder**. With an empty playlist and shuffle off, open one local video named like `Series.S01E09.mp4` or `Series 1x09.mkv`. Kadrio adds episodes 10, 11 and so on from that folder in numerical order. It stops at a missing episode, multiple versions of the same episode or the end of the season. You can remove or reorder the added episodes before they play.

This option is off by default. Opening several files together, adding to an existing playlist or loading a saved playlist preserves your selection.

Open **View → Playlist** to see the queue. Playback advances automatically when an item finishes.

Choose **Media → Saved playlists** to save the current queue under a new name. The list preserves file order and repeated entries, excluding the built-in demo. Select a saved name and choose **Add to queue** to append its files without interrupting playback. Missing files are skipped. **Delete** removes only the saved list.

- **Search** matches part of a filename, ignoring case. Use the funnel to show **Audio** or **Video** by filename extension. A file in a mixed-use format such as MP4 appears under Video even if it contains only audio. Select **×** beside the result count or press **Escape** in the search field to show all entries.
- Searching and filtering leave playback, Next, Previous and saved order unchanged. Removing a result removes that entry from the queue. **Clear playlist** clears the entire queue, including hidden entries.
- **Sort playlist by name** puts the queue in A–Z or Z–A order. Shuffle keeps its own playback sequence. Clear filters to reorder entries and wait for any folder scan to finish before sorting.
- **Add files** appends individual files without interrupting playback.
- **Add folder** shows a running file count while Kadrio scans subfolders. You can play a movie as soon as it appears. Duration and format details load separately for visible local files. Choose **Cancel folder scan** (× beside the count) to keep the entries already listed and continue playback. **Clear playlist** stops playback and removes all entries.
- Kadrio skips hidden entries and symbolic links. When the scan finishes, it sorts the new files by path unless you edited the list during the scan.
- **Select a filename** to play it. Use its **…** menu to move it up or down or remove it from the playlist. Removing an entry leaves the file on disk.
- **Drag the six dots** beside a filename to reorder the queue without interrupting playback. The line shows where the item will land. Hold near the top or bottom to scroll. Press **Escape** or release outside the list to cancel. If a folder scan adds more rows during a drag, repeat the move after the scan finishes.
- Choose **Clear playlist** to stop playback and remove every queued item. This does not delete media files or saved playlists.

## Keyboard shortcuts

On macOS, press **⌘Q** or choose **Quit** from the Kadrio or Kadrio Pro application menu. This shortcut stays reserved, including in picture-in-picture. If Pro has unfinished conversions, choose **Keep open** or **Save queue and quit**.

Open **View → Preferences → Shortcuts** to customise the 34 player commands. Select a shortcut button and press a key, optionally with modifiers. **Esc** cancels recording. **Backspace** clears a binding. If another command already uses the shortcut, Kadrio names that command and keeps both assignments unchanged. Clear the old assignment first to move a shortcut.

Choose **Reset** for one command or **Restore section defaults** for all shortcuts. **Apply** or **OK** saves the changes immediately. **Cancel** discards edits since the last Apply. Stop and Picture-in-picture start unassigned.

The table shows the defaults. Use **Command** instead of **Ctrl** on macOS. Escape and the playlist editing keys in the last three rows stay reserved.

| Shortcut | Action |
| --- | --- |
| Ctrl+O | Open files |
| Ctrl+Shift+O | Add files |
| Ctrl+Shift+F | Add folder |
| Space | Pause or resume |
| ← / → | Seek backward or forward five seconds |
| Ctrl+← / Ctrl+→ | Previous or next item |
| [ / ] / = | Slow down, speed up or reset to normal speed |
| , / . | Pause and step to the previous or next frame |
| S | Toggle shuffle |
| M | Mute or unmute |
| Ctrl+Shift+A | Choose an audio output and adjust sync |
| F / Esc | Toggle fullscreen / exit fullscreen |
| Ctrl+Shift+S | Open a subtitle file |
| Ctrl+Alt+S | Save the current video frame as a PNG screenshot |
| Ctrl+Shift+T | Adjust subtitle timing and text appearance |
| V | Hide or show loaded subtitles |
| Ctrl+I | Show file details |
| Ctrl+G | Go to time |
| Ctrl+= / Ctrl+− / Ctrl+0 | Zoom in, zoom out or reset zoom |
| Ctrl+J | Show playback statistics |
| Ctrl+L | Show or hide the playlist |
| Ctrl+B | Bookmark the current position |
| Ctrl+Shift+B | Browse, rename or delete bookmarks |
| Ctrl+Shift+L | Save a playlist or append a saved list |
| Ctrl+, | Open preferences |
| ↑ / ↓ / Enter | Browse with the arrows and play the highlighted item with Enter |
| Alt+↑ / Alt+↓ | Move the highlighted item up or down |
| Delete / Backspace | Remove the highlighted item |

## Export a meme clip in Kadrio Pro

1. Open a local SDR video and choose **Media → Export meme clip**. To start at a saved moment, press **Ctrl+Shift+B** and click the scissors beside the bookmark. The editor pauses playback and uses your default clip length. Near the end it shortens the clip or moves the start back just enough to include two seconds. Closing the editor returns you to your original playback position.
2. Drag the white marker on the upper timeline to find a moment in the full video, then choose **Set start**. On the lower timeline, drag the thin markers at either end of the orange selection. The left marker previews the first frame and the right marker previews the frame just before the cut. You can grab slightly to either side of each line. Drag the middle to move the whole clip or type times in seconds to three decimal places.
3. Choose a framing preset. Drag inside the orange rectangle to position it and drag a corner to resize it. With the rectangle focused, arrow keys move one pixel, Shift moves ten pixels and Ctrl+Arrow resizes. **Freeform** lets you change width and height independently.
4. Type a caption, adjust its placement and outline, then select **Play loop**. Captions wrap into centered lines at the selected font size. Long words can break across lines. If the caption is too tall for the crop, shorten it or reduce **Size %** before exporting. The size estimate varies with motion and image detail.
5. Choose **GIF** for a silent 2–10 second loop at 15 fps, or **MP4** for H.264 at 30 fps. MP4 includes the selected audio track by default. Clear **Include selected audio** for a video-only clip. Enable **Allow longer MP4 clips** for a longer selection.
6. Choose **Export** and pick an unused filename. If a conversion is running, choose **Queue export**. Pending clips can be edited until encoding starts. The export panel shows the queue and offers **Play result** or **Reveal file** for the latest result. Find earlier exports in their destination folders.

For selections up to 10 seconds long, the lower timeline shows up to 30 seconds around your clip. While you drag, the last frame stays visible until the next one is ready. If you move quickly, the preview may skip intermediate frames and catch up when you stop.

## Convert in Kadrio Pro

Pro exports video, audio and subtitles. Available profiles depend on the source tracks and bundled FFmpeg.

| Setting | Output |
| --- | --- |
| WebM | SDR or PQ/HLG video encoded as VP9 at CRF 32; optional stereo Opus at 128 kb/s |
| MP4 | SDR video encoded as H.264; optional stereo AAC at 160 kb/s |
| MKV | Selected video and optional audio streams copied without re-encoding |
| MP3 | One selected audio track exported as stereo MP3 at 192 kb/s |
| SRT | One selected text subtitle track exported as SubRip text |
| SUP | One selected bitmap subtitle track exported as PGS |
| Destination | An unused local file with the profile's extension; the filesystem must support hard links |

WebM and MP4 support up to 8192 × 4320 pixels. MP4 requires SDR. HDR WebM requires a 10-bit VP9 encoder. Audio extraction creates stereo MP3. Exporting styled ASS text as SRT keeps text and timing but removes styling; SUP preserves bitmap graphics.

1. Open a file and choose **Media → Convert**. Profiles requiring unsupported source tracks or missing FFmpeg encoders are hidden.
2. Select an export profile and its video, audio or subtitle tracks. Review **Omitted tracks** for video exports.
3. Choose **Browse** to change the destination, then **Export** or **Queue export**.
4. Choose **Hide** to keep watching. Reopen **Media → Conversion progress** to check or cancel the job.
5. After verification, choose **Play result** for video output or **New conversion** to use the current playlist item.

Exporting an ASS or styled subtitle track to SRT keeps its text and timing but removes styling. SUP keeps bitmap subtitle graphics.

### Manage the conversion queue

| Goal | Action |
| --- | --- |
| Queue the selected profile | Choose **Queue export** in the dialog. Pro saves the profile, selected tracks and destination, then runs one job at a time in submission order. |
| Queue a WebM video | Choose **Media → Queue current video** and a destination. |
| Batch a folder | Choose **Media → Queue folder for WebM conversion**. Pro checks supported SDR and HDR videos in the folder and subfolders, then places each output next to its source. |
| Stop a job | Choose **Remove** for a queued job or **Cancel conversion** for the active one. The original file stays intact. |
| Recover after failure | Correct the problem and choose **Retry**, or choose **Start next** to continue the queue. |
| Resolve a filename conflict | Choose **Save as** on the same filesystem to keep the verified output without overwriting the existing file. |
| Quit with jobs pending | Choose **Keep open** or **Save queue and quit**. Queued and completed jobs persist between launches. |

Switching playlist items leaves an active conversion running. If the app exits during conversion, Pro checks the source again and restarts the active job from the beginning next time. Pro checks the WebM header, tracks, decoded samples and available duration information before reporting 100%.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| File missing after a folder scan | Check the [folder scan column](#supported-media). Try **Open files → All files** for a compatible file with another extension. |
| File will not open | Confirm the local file is readable. Choose **Retry** or **Skip** if another item is queued. |
| Missing picture or sound | Check **View → File details** for unavailable decoders. For sound, also check mute, volume and the selected audio track. |
| Audio output unavailable | Reconnect the device or choose another output with **Ctrl+Shift+A**. Press **Play** to retry if needed, or choose **Play without audio** to continue silently. |
| Missing subtitles | Check **Video → Subtitles**, press **V** if hidden, or open the file manually. External text files are limited to 8 MiB and SUP files to 128 MiB. |
| Timeline disabled | Seeking requires a known duration. |
| App fails to launch | Extract the complete package again. On macOS, check whether the system blocked the unnotarized build. |
| Export cannot be saved | If the destination disappears or has too little space, use **Save as** to save the verified result elsewhere without encoding again. Keep Pro open until the save finishes. |
| Conversion will not start | Check the source, destination, free space and filename. If the bundled encoder is missing, reinstall the complete Pro package. |

See [missing features by priority](README.md#missing-features-by-priority) for proposed improvements. For build instructions, tests and sample files, see the [README](README.md) and [fixture guide](tests/fixtures/README.md).
