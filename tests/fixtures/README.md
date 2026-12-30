# Reader fixtures

`seek-hevc.mkv` pairs 25 fps synthetic video with FLAC. Its 96 × 64 frames distinguish delayed HEVC output from the 128 × 72 H.264 frames in `av.mp4`. Regenerate from this directory with FFmpeg.

```sh
ffmpeg -f lavfi -i testsrc2=s=96x64:r=25:d=2 -f lavfi -i sine=r=48000:d=2 \
  -c:v libx265 -x265-params pools=1:keyint=25 -c:a flac seek-hevc.mkv
```

`chapters.mp4` and `chapters.mkv` copy the video stream from the synthetic `av.mp4` fixture. Both carry two chapters, “Opening” at 0 ms and “Part two” at 640 ms, ending at 1280 ms. They have no audio so the menu test can pause and seek without an output device.

The DASH test serves a four-second static manifest with separate audio and video segments. Regenerate it from the repository root with FFmpeg.

```sh
ffmpeg -f lavfi -i color=blue:s=64x48:r=10:d=4 -f lavfi -i anullsrc=r=48000:cl=stereo:d=4 \
  -c:v libx264 -g 10 -bf 0 -c:a aac -f dash -seg_duration 1 \
  -init_seg_name 'init-$RepresentationID$.mp4' -media_seg_name '$RepresentationID$-$Number$.m4s' \
  tests/fixtures/dash/index.mpd
```

The loopback server in `network_playback.py` builds playlists from four one-second HLS segments. Regenerate them from the repository root with FFmpeg.

```sh
ffmpeg -f lavfi -i color=blue:s=64x48:r=10:d=4 -f lavfi -i anullsrc=r=48000:cl=stereo:d=4 \
  -c:v libx264 -g 10 -bf 0 -c:a aac -f hls -hls_time 1 \
  -hls_segment_filename 'tests/fixtures/hls/%d.ts' - > /dev/null
```

`long-seek.mp4` covers two hours at one frame per second with up to 30 seconds between keyframes. Regenerate it with `ffmpeg -f lavfi -i testsrc2=s=32x24:r=1:d=7200 -c:v mpeg4 -g 30 -q:v 12 -movflags +faststart long-seek.mp4`. Its timestamps exercise long jumps without a large fixture.

Run `python tests/fixtures/generate_formats.py` from the repository root with a full FFmpeg build to regenerate the one-second format fixtures. The AC-3 and FLAC clips exercise six and eight channels respectively. Tests use the committed clips and require no encoder.

Generate `angles.mp4` with the second video stream marked as default.

```sh
ffmpeg -f lavfi -i color=red:s=64x48:r=25:d=3 -f lavfi -i color=blue:s=96x54:r=25:d=3 \
  -f lavfi -i sine=d=3 -map 0:v -map 1:v -map 2:a -metadata:s:v:0 language=eng \
  -metadata:s:v:1 language=deu -disposition:v:0 0 -disposition:v:1 default \
  -c:v mpeg4 -c:a aac -b:a 32k angles.mp4
```

`hd.mp4` is a one-second red H.264 clip for decoder switching, paused playback, and frame lifetime tests. It was generated with `ffmpeg -f lavfi -i color=red:s=1280x720:r=25:d=1 -c:v h264_nvenc -pix_fmt yuv420p -g 25 -bf 2 hd.mp4`.

Generate `av.mp4` in this directory with FFmpeg using the built-in test pattern and sine source.

```sh
ffmpeg -f lavfi -i "testsrc2=size=128x72:rate=25:duration=1.28" \
  -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=1.28" \
  -map 0:v -map 1:a -c:v libx264 -pix_fmt yuv420p -crf 30 -bf 3 -g 32 \
  -c:a aac -b:a 64k -metadata:s:a:0 language=eng -movflags +faststart av.mp4
```

The clip contains 32 video frames, including reordered H.264 frames, and 61,440 mono samples after AAC priming. Its duration is 1.28 seconds. The intentionally invalid `corrupt.mp4` contains plain text. Tests use the checked-in fixtures, so running them requires no encoder or command-line tools.

Generate the 250 ms audio-only fixture with `ffmpeg -f lavfi -i "sine=frequency=660:sample_rate=8000:duration=0.25" -c:a pcm_s16le tone.wav`. The external playlist references the valid MP4 so the test fails if the reader follows that reference.

`tracks.mp4` adds a silent German track to the original English tone. The player tests distinguish the tracks by their decoded samples.

```sh
ffmpeg -i av.mp4 -f lavfi -i "anullsrc=r=48000:cl=mono:d=1.28" \
  -map 0:v -map 0:a -map 1:a -c copy -c:a:1 aac -metadata:s:a:1 language=deu \
  -disposition:a:0 default -disposition:a:1 0 tracks.mp4
```

`rotated-vfr.mp4` has no audio. Its 96 × 64 frame uses a 4∶3 sample aspect ratio and a 90° counterclockwise display rotation. The red half appears at the bottom of the 64 × 128 picture. The frame at 100 ms lasts until 400 ms.

```sh
ffmpeg -f lavfi -i "color=black:s=96x64:r=10:d=1.2" \
  -vf "drawbox=x=0:y=0:w=48:h=64:color=red:t=fill,setsar=4/3,select='not(eq(n,2)+eq(n,3)+eq(n,7))'" \
  -fps_mode vfr -c:v libx264 -bf 0 -g 12 vfr-source.mp4
ffmpeg -display_rotation 90 -i vfr-source.mp4 -c copy rotated-vfr.mp4
```

`gap.mkv` omits 100 ms of audio starting at 200 ms. In `offset.mp4`, audio begins after more than 512 video frames and lasts about two seconds beyond the video.

```sh
ffmpeg -f lavfi -i "sine=r=8000:d=0.5" -af "asetnsamples=n=800,aselect='not(eq(n,2))'" -c:a pcm_s16le gap.mkv
ffmpeg -f lavfi -i "color=s=64x48:r=60:d=10" -itsoffset 9 -f lavfi -i "anullsrc=r=48000:cl=mono:d=3" -c:a aac -c:v libx264 offset.mp4
```

### Subtitle fixtures

`captions.srt` tests multiline UTF-8 text and a silent gap. `words.vtt` contains overlapping cues. `dialogue.ass` includes a style tag, comma and hard line break. Generate the silent video samples from this directory.

```sh
ffmpeg -i rotated-vfr.mp4 -i captions.srt -map 0:v -map 1:s -c:v copy -c:s mov_text -metadata:s:s:0 language=eng timed.mp4
ffmpeg -i rotated-vfr.mp4 -i captions.srt -i dialogue.ass -map 0:v -map 1:s -map 2:s -c copy -metadata:s:s:0 language=eng timed.mkv
```

`export-subtitles.mkv` combines the rotated H.264 sample, `captions.srt` and `bar.sup` to test text and bitmap subtitle exports in Pro.

```sh
ffmpeg -i rotated-vfr.mp4 -i captions.srt -i bar.sup -map 0:v:0 -map 1:s:0 -map 2:s:0 \
  -c copy -f matroska export-subtitles.mkv
```

`styled.ass` moves a red rectangle across a transparent canvas. The Python script generates `bar.sup`, which shows a white bar for 600 ms, and uses FFmpeg to create `disc-subs.mkv` with DVD and DVB versions. The DVB region has two transparent columns so FFmpeg 6 can read the row terminators. Run these commands from this directory with FFmpeg on the path.

```sh
python generate_pgs.py
ffmpeg -i rotated-vfr.mp4 -i bar.sup -i styled.ass -map 0:v -map 1:s -map 2:s -c copy graphics.mkv
```

## HDR clips

The 128 × 72 clips use FFmpeg testsrc2 and contain ten VP9 profile 2 frames. Generate each with TRANSFER set to smpte2084 or arib-std-b67. The copy pass ensures that the WebM container carries the transfer and primaries.

```sh
ffmpeg -f lavfi -i testsrc2=size=128x72:rate=10:duration=1 -pix_fmt yuv420p10le -colorspace bt2020nc -color_primaries bt2020 -color_trc "$TRANSFER" -c:v libvpx-vp9 -profile:v 2 -threads 2 temp.webm
ffmpeg -i temp.webm -c copy -color_trc "$TRANSFER" -color_primaries bt2020 "$TRANSFER.webm"
```

These synthetic inputs exercise tagged transfer functions and output decoding. They are unsuitable for grading display accuracy.

Generate the two English tracks for forced subtitle selection from the timed fixture.

```sh
ffmpeg -i timed.mkv -map 0:v:0 -map 0:s:0 -map 0:s:0 -c copy -metadata:s:s:0 language=eng -metadata:s:s:1 language=eng -disposition:s:0 forced+default -disposition:s:1 0 forced.mkv
```
