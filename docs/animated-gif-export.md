# Meme clip export

**Kadrio Pro on Windows, macOS and Linux.** See the [user guide](../USER_GUIDE.md#export-a-meme-clip-in-kadrio-pro) for the current controls. One editor exports a video section as an animated GIF or MP4 meme clip. It combines trim handles, a precise movable crop frame, preview and optional captions. The initial selection is five seconds. GIF clips must be 2–10 seconds. MP4 defaults to 2–10 seconds and can enable a longer duration for ordinary social clips.

## Example

At 00:42 in a landscape video, choose **Media → Export meme clip**. Choose **Portrait 9:16**, drag the crop frame over the subject, and move the timeline handles to 00:42 and 00:47. Add an optional caption, choose MP4 with audio muted, and preview the loop. Export creates a new file, then offers **Play result** and **Reveal file**. The source stays intact.

## Editor

Choose **Media → Export meme clip** or **Export meme clip** in the conversion dialog.

| Area | Controls and behavior |
| --- | --- |
| Preview | Show a video frame with a clear crop rectangle and dimmed outside area. Drag the rectangle to place the exact exported region. Drag its corners to resize while preserving the chosen ratio. Provide a play/pause loop preview with optional MP4 audio. |
| Timeline | Show distinct start and end handles and the playhead. Drag either handle to edit that endpoint. Drag between handles to move the complete selection without changing its duration. |
| Time fields | Edit start and end in seconds with millisecond precision. The duration updates automatically. |
| Framing | Offer **Full frame**, **Portrait 9:16**, **Square 1:1**, **Landscape 16:9**, **Freeform**, and named social presets. Show output dimensions. |
| Captions | Offer optional top or bottom text, font, size, color, outline and safe margins. Preview captions within the crop. |
| Output | Choose GIF or MP4. Show dimensions, frame rate, audio mode, estimated file size and relevant quality controls before export. Offer **Export**, **Queue export** and **Cancel**. |

Pause the player when opening the editor. Keep the editor's playhead independent. On closing, restore the original playback position and play/pause state if the same item is still loaded. An export continues in the background when the user changes playlist items.

## Time selection

- Use a full-video scrubber above the trim timeline. For selections of 10 seconds or less, center a 30-second window on the selection when opening the editor, clamped to the source bounds. Keep the window steady while both endpoints fit. Use the full timeline for longer selections.
- Draw slim vertical markers with a 22-pixel grab area. Align the selection edges with the centers of the markers. Dragging the start requests the picture at the start time. Dragging the end requests the picture one millisecond before the exclusive end.
- Keep the last decoded picture visible while seeking. During rapid drags, let the current decode finish and retain only the newest pending position. Settle on the final requested frame when dragging stops. Clear pending requests when closing the editor.
- Accept a seekable local video track with a known playable span of at least two seconds. Select the current video track initially. Exclude cover art, live inputs and audio-only files with a clear explanation.
- Use the displayed media timeline. Start is inclusive and end is exclusive. Never include a frame from the next scene just because its timestamp equals the end.
- For a video starting at zero, initialize duration to the smaller of 5,000 ms and the available video length. Start at the current position, shifted back only as far as necessary to fit. Apply the same rule relative to the selected track's first playable timestamp when it starts late. Ignore trailing audio.
- GIF duration must be **2–10 seconds inclusive**. MP4 uses the same range by default and offers **Allow longer MP4 clips**. The longer limit follows available source duration. Constrain handles to valid duration. If typed values are invalid, show an inline error and disable export. Never silently change typed times.
- Use the start and end fields for precise keyboard adjustments. Use presentation timestamps for variable-rate media. Scrubbing or playing the loop cannot change either endpoint.

## Cropping and output

Render a video frame in the preview with the crop rectangle positioned over the picture. Let the user drag the rectangle to the exact region they want to export. Apply display rotation and correct non-square pixels before calculating the crop. Exclude player letterboxing, subtitles, controls and overlays.

| Mode | Initial crop | Output for a 1920 × 1080 source |
| --- | --- | --- |
| Full frame (default) | Entire displayed picture, original aspect ratio | 640 × 360 |
| Portrait 9:16 | Largest centered 9:16 rectangle | 360 × 640 |
| Square 1:1 | Largest centered square | 640 × 640 |
| Landscape 16:9 | Largest centered 16:9 rectangle | 640 × 360 |
| Freeform | Entire picture initially, then user-adjustable | 640-pixel maximum long edge |

Drag inside the rectangle to move it precisely over the desired part of the frame. Drag a corner to resize with the ratio locked. Keep the entire crop inside the picture. Arrow keys move a focused crop by one display pixel, Shift+Arrow by ten. Provide keyboard-accessible size controls. Reset recenters the largest crop for the current ratio. Full frame disables crop handles.

Store one fixed crop for the whole clip in normalized display coordinates. Resizing the window must preserve it. Preview and export share the same transform and rounding. Scale proportionally without enlarging the crop. Start with a 640-pixel long edge and allow smaller sizes or up to 1280 for MP4. For 9:16 use the largest integer multiple of 9 × 16 that fits. Prevent resizing below that minimum. Show small-source output dimensions before export.

Reels / Shorts uses 9:16, Square post uses 1:1 and Landscape post uses 16:9. Selecting a preset sets the maximum long edge to 640 pixels for GIF or 1280 for MP4. Frame rates follow the output format. The user can move the crop inside the preset. **Custom** retains the chosen ratio and size without claiming platform optimization.

## Captions

Preview and export use the same caption layer at the final crop dimensions. Text wraps at word boundaries while keeping the selected font size. Words wider than the available space break across lines. Each line is centered, and the full block sits at the selected top or bottom margin. If the block cannot fit, the editor shows a warning and disables export until the caption fits. Caption content and styling remain editable in queued jobs.

## Export formats

### GIF

Export silently with infinite looping and a target of 15 frames per second. Sample by presentation time, starting with the picture visible at the in-point. Quantize cumulative frame boundaries to centiseconds so individual delay rounding does not accumulate. Match the requested total duration within 10 ms. Generate a palette from selected, cropped and captioned frames, then apply dithering. Show an estimated output size and offer **Smaller file**, **Balanced** and **Higher color quality**. Explain that GIF uses a limited palette. HDR tracks require a separate SDR conversion before editing.

### MP4

Use H.264 video in MP4 with a 30 fps default. Offer **Mute** or the selected source audio track, with mute as the meme default. Do not include an audio track when muted. Resample variable-frame-rate input predictably and keep the preview's trim and crop. Show estimated size based on duration, resolution, quality and audio. Offer **Smaller file**, **Balanced** and **Higher quality**. Preserve SDR color correctly. The editor accepts SDR video.

## Pro integration

- Add a **Meme clip** job type without changing saved profile identifiers. Keep the editor and implementation under [features/convert](../features/convert/), so Basic still builds without that directory.
- Check bundled encoders, muxers and GIF palette filters at runtime. Disable unavailable outputs with an explanation. Use the existing serial queue, process runner, temporary output, cancellation, conflict handling and recovery.
- Persist source identity, video stream, trim, crop, output size, preset, captions, format, quality, frame rate, audio mode and destination. Restore the exact edit on retry. Reject a changed source or missing track before encoding.
- Suggest a name such as `movie-00h00m42s-meme.gif` or `.mp4`. Cancelled or failed jobs do not publish partial outputs.
- Validate the finished GIF's frame count, dimensions, delays, looping and absence of audio. Validate MP4 duration, streams, dimensions, frame rate, audio mode and complete decode.
- After success, offer **Play result**, **Reveal file** and **New meme clip**. Keep the source unchanged.

## Acceptance tests

1. A 1.999-second video is ineligible. A two-second selection succeeds for both formats. A ten-second GIF succeeds. A 10.001-second default range is rejected. Longer MP4 works only with **Allow longer MP4 clips** enabled.
2. Opening at 58 seconds in a 60-second video selects 55–60 seconds. Moving the range against either end keeps its length.
3. Use a labeled grid with colored corners to verify all five crop modes. Move the frame to each edge, resize the window and compare preview with decoded output. Repeat with rotation and non-square pixels.
4. Use variable-frame-rate media with a scene change at the out-point. Check first and last frames, total duration, GIF looping and absent audio. Check MP4 muted and audio-enabled exports.
5. Test each social preset's dimensions and frame rate. Compare estimated and actual size for each quality choice.
6. Verify captions in preview and output against bright and dark scenes. Check queue persistence and exact recovery of crop, timing, captions, preset, audio mode and format.
7. Cancel export, simulate disk exhaustion, missing tools and competing destinations. Ensure there are no partial results and existing files remain intact. Play the published result from the completion action.
8. Test keyboard-only crop, timing, caption and format editing. Verify Basic has no Meme clip export action.
