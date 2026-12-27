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

## Make a GIF or MP4 meme clip

Open a local SDR video at least two seconds long and choose **Media → Export meme clip**. Playback pauses while you edit. The initial selection is five seconds, or the whole video if it is shorter.

1. **Find the scene.** Drag the white marker on the upper timeline to move through the full video. Choose **Set start** to move the selection to that point.
2. **Trim the clip.** Drag the slim markers at the ends of the orange selection on the lower timeline. The left marker shows the first frame. The right marker shows the picture just before the cut. Grab slightly to either side of the line or type seconds to three decimal places in **Start (s)** and **End (s)**.
3. **Move the selection.** Drag the orange middle to keep the duration. For clips up to 10 seconds, the lower timeline shows up to 30 seconds around the selection. When you drag quickly, the previous picture stays visible while the next frame loads. Pause briefly to see the exact frame at the marker.
4. **Frame the subject.** Keep the full frame or choose 9:16, 1:1, 16:9 or **Freeform**. Drag inside the crop to move it and use the corners to resize. Add a caption if you want one.
5. **Preview and save.** Choose **Play loop** to check the cut. GIFs are silent, run at 15 fps and last 2–10 seconds. MP4 clips run at 30 fps and start muted. For MP4 you can enable **Include selected audio** or **Allow longer MP4 clips**. Choose **Export** or **Queue export** and select an unused filename.

### Finding your export

The export panel shows queued jobs. Use **Play result** or **Reveal file** for the latest clip. Earlier exports are in their destination folders.

Pro encodes and verifies the clip in the system temporary folder before copying it to your destination. If the transfer fails, choose **Save as…** to save the verified clip elsewhere without encoding it again.

## Folder queue

Choose **Media → Queue folder for WebM conversion** to add supported SDR and HDR videos from a folder and its subfolders. Outputs use the Video folder, initially beside each source.

## Set default folders and clip options

Open **View → Preferences → Save locations** (`Ctrl+,`). Use **Browse…** beside **Default export folder** or choose separate folders for Video, Audio, Animated GIFs, MP4 meme clips and Subtitles. MP4 clips follow Video unless you override them. Click **Apply**. Jobs already in the queue keep their destinations.

In **Meme clips**, choose the initial format, crop shape, duration (2–10 seconds), quality and MP4 audio. These choices apply to new clips.
