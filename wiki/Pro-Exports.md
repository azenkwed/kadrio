# Export in Kadrio Pro

Pro exports local video, audio and subtitle files while playback continues. Choose **Media → Convert** to open the export dialog. The profile list shows formats supported by the source and bundled FFmpeg. Remote streams are playback-only.

| Profile | Output | Behavior |
| --- | --- | --- |
| WebM | `.webm` | VP9 video (10-bit for PQ and HLG) and optional stereo Opus audio |
| MP4 | `.mp4` | H.264 video and optional stereo AAC audio |
| MKV stream copy | `.mkv` | Copies the selected video and audio streams without re-encoding |
| MP3 audio | `.mp3` | Extracts the selected audio track as stereo MP3 |
| Text subtitles | `.srt` | Exports the selected text subtitle track as SubRip |
| Bitmap subtitles | `.sup` | Exports the selected bitmap subtitle track as SUP/PGS |

Select the desired tracks, choose an unused filename with the matching extension and select **Queue export**. Jobs run in order, and the queue is saved between launches. An interrupted active job is checked against its source and restarted from the beginning.

The original media file is kept unchanged. Pro verifies completed exports before publishing them. Subtitle styling may not carry over to SRT because the format does not preserve all source styling.

## Folder queue

Choose **Media → Queue folder for WebM conversion** to add supported SDR and HDR videos from a folder and its subfolders. Output files are placed beside their sources with `-converted.webm` appended to the base name.
