# Export a video clip as an animated GIF

**Proposed for Kadrio Pro on Windows, macOS and Linux.** The requested behavior is a 3–10 second selection with full-frame, portrait 9:16 and square 1:1 framing. Edition, defaults and output settings below are proposed design choices. No release milestone is assigned.

## Example

At 00:42 in a landscape video, choose **Media → Export animated GIF**. The editor opens on a five-second range. Choose **9:16**, drag the portrait rectangle over the subject and preview the loop. Choose **Export** to save a silent, repeating 360 × 640 GIF from 00:42 up to 00:47. The original video stays intact.

## Editor

Use the same editor from the Media menu and the **Animated GIF** profile in **Media → Convert**.

| Area | Controls and behavior |
| --- | --- |
| Preview | Show the selected video track with a dimmed area outside the crop. **Play loop** repeatedly previews just the selection. **Pause** and scrubbing work without sound. |
| Timeline | Show two trim handles, a playhead and the selected interval. Drag the middle to move the entire interval while keeping its duration. |
| Timing | Expose editable **Start** and **End** fields in hours, minutes, seconds and milliseconds. Show the resulting duration beside them. |
| Framing | Offer **Full frame**, **Portrait 9:16**, **Square 1:1** and **Reset crop**. Show final pixel dimensions beside the chosen option. |
| Output | Show destination, resolution, frame rate and duration before encoding. Offer **Export**, **Queue export** and **Cancel**. |

Pause the player when opening the editor. Keep the editor's playhead independent. On closing, restore the original playback position and play/pause state if the same item is still loaded. An export continues in the background when the user changes playlist items.

## Time selection

- Accept a seekable local video track with a known playable span of at least 3,000 ms. Initially select the current video track. Exclude cover art, live inputs and audio-only files. Explain why an ineligible source cannot be exported.
- Use the displayed media timeline. Start is inclusive and end is exclusive. Never include a frame from the next scene just because its timestamp equals the end.
- For a video starting at zero, initialize duration to the smaller of 5,000 ms and the available video length. Start at the current position, shifted back only as far as necessary to fit. Apply the same rule relative to the selected track's first playable timestamp when it starts late. Ignore trailing audio.
- Keep the duration between **3,000 and 10,000 ms inclusive**. Constrain dragged handles at the boundary. Show an inline error and disable both export actions for invalid typed values. Never silently change a typed interval.
- Arrow keys nudge a focused handle by one displayed frame. Use presentation timestamps for variable-rate media. Scrubbing or playing the loop cannot change either endpoint.

## Cropping and output

Apply display rotation and correct non-square pixels before calculating the crop. Exclude player letterboxing, subtitles, controls and overlays.

| Mode | Initial crop | Output for a 1920 × 1080 source |
| --- | --- | --- |
| Full frame (default) | Entire displayed picture, original aspect ratio | 640 × 360 |
| Portrait 9:16 | Largest centered 9:16 rectangle | 360 × 640 |
| Square 1:1 | Largest centered square | 640 × 640 |

Drag inside the rectangle to pan. Drag a corner to resize with the ratio locked. Keep the entire crop inside the picture. Arrow keys move a focused crop by one display pixel, Shift+Arrow by ten. Provide keyboard-accessible size controls. Reset recenters the largest crop for the current ratio. Full frame disables crop handles.

Store one fixed crop for the whole clip in normalized display coordinates. Resizing the window must preserve it. Preview and export share the same transform and rounding. Scale proportionally to a maximum long edge of 640 pixels without enlarging the crop. For 9:16 use the largest integer multiple of 9 × 16 that fits. Prevent resizing below that minimum. Show small-source output dimensions before export.

Export a silent GIF with infinite looping and a target of 15 frames per second. Sample by presentation time, starting with the picture visible at the in-point. Quantize cumulative frame boundaries to centiseconds so individual delay rounding does not accumulate. Match the requested total duration within 10 ms. Generate a palette from the selected, cropped frames and apply dithering. For HDR, use the player's SDR mapping when supported. Otherwise disable export for that track and explain why.

## Pro integration

- Add a GIF profile after the existing values in [WebmConverter](../features/convert/WebmConverter.h) to preserve saved profile IDs. Keep all encoder dependencies and the editor under [features/convert](../features/convert/). Basic must still build without that directory.
- Check the bundled encoder, GIF muxer and required filters, including palette generation and application. Use the existing argument-list runner and serial queue. Seek with enough preroll to decode the first visible frame, then trim precisely. Bound memory by processing the cropped, scaled frames for the selected range only.
- Persist source identity, video stream index, trim points, crop mode and rectangle, output dimensions, frame rate and destination. Retry and recovery must restore the same edit. Reject a changed source or missing track before encoding.
- Suggest a name such as `movie-00h00m42s.gif`. Use the queue's temporary output, cancellation, collision handling and **Save as** flow. Validate the complete animation, dimensions, delays, loop metadata and absence of audio before publishing. Offer **Reveal file** on success.

## Acceptance tests

1. A 2.999-second video is ineligible. A 3-second video exports in full. An exactly 10-second range succeeds. A 10.001-second typed range cannot be queued.
2. Opening at 58 seconds in a 60-second video selects 55–60 seconds. Moving the range against either end keeps its length.
3. Use a labeled grid with colored corners to verify all three output sizes above. Move a square to the right edge, resize the window and compare the preview with decoded GIF frames. Repeat with portrait rotation and non-square pixels.
4. Use a variable-rate clip with a scene change at the out-point. Check the first and last pictures, total delay, infinite looping and absence of audio. Repeat with a non-default video stream.
5. Queue two different crops from one source, restart and verify that each retains its own settings. Cancel mid-export and simulate disk exhaustion, missing tools and a competing destination. No partial result may appear or existing file be replaced.
6. Exercise keyboard-only editing in Qt Quick Test, validate generated GIFs independently in Pro integration tests, and confirm Basic contains no GIF export action.
