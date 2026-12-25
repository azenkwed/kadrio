# Playback

Drop local files onto the window, use **Media → Add files**, or add a folder. Folder scans include readable MP4, M4V, MOV, MKV, MKA, WebM, M4A, 3GP, 3G2, AVI, TS, MTS, M2TS, MPG, MPEG, MP3, WAV, FLAC, OGG, OGA, OPUS, AAC, ASF and WMV files, sorted by path.

Choose **Media → Open network stream** for HTTP/HTTPS media, including unencrypted HLS and DASH streams when supported by the installed FFmpeg libraries. Referenced resources must also use HTTP/HTTPS. URLs with embedded credentials are rejected.

Choose **Media → Open disc folder** and select a mounted, unencrypted disc or its VIDEO_TS or BDMV folder. Kadrio queues DVD title parts (skipping menu VOBs) or Blu-ray M2TS clips in filename order. Chapters, menus, seamless branching and decryption are unavailable.

Software playback maps PQ and HLG to SDR. When available, it uses HDR10+ MaxSCL or Dolby Vision source peak data for compatible base layers. Full dynamic metadata rendering and Dolby Vision reshaping are unavailable. Pro can encode PQ and HLG as 10-bit VP9 WebM or copy streams to MKV. WebM does not preserve dynamic metadata.

## Controls

- **Space** pauses or resumes playback.
- **Left** and **Right** seek. **,** and **.** step through frames.
- **[** and **]** change playback speed. **=** restores normal speed.
- **F** enters fullscreen. **Escape** exits it.
- In fullscreen, moving the pointer reveals the bottom controls. They hide after the pointer has been still for one second.

The Playback menu includes speed, repeat, shuffle and frame stepping. The playlist can reorder or remove items while playback continues.

Save the current video frame as a PNG with **Video → Save screenshot** or **Ctrl+Alt+S**.

Choose **View → Picture-in-picture** to open a compact, always-on-top video window. It follows the active video while the main player remains available.

Choose **Video → Picture controls** to adjust brightness, contrast and saturation. A value of 100% is neutral; these adjustments use software processing.

## Audio output and sync

Open **Audio → Output device and sync** to follow the system default or choose a specific output device. Set audio delay there to adjust manual A/V sync, adjust bass, mid and treble by ±12 dB, and enable surround output when the device supports 5.1 or 7.1 channels. Kadrio reconnects when a selected output device becomes available again.

## Subtitles

Kadrio supports external SRT, ASS and SSA subtitles, along with text and bitmap subtitles embedded in supported media. Choose a subtitle track from the Subtitles menu. Subtitle size and delay are available in subtitle settings.

For all keyboard shortcuts and media details, see [the full user guide](https://github.com/azenkwed/kadrio/blob/main/USER_GUIDE.md).
