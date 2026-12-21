# Reader fixtures

Generate `av.mp4` in this directory with FFmpeg using the built-in test pattern and sine source.

```sh
ffmpeg -f lavfi -i "testsrc2=size=128x72:rate=25:duration=1.28" \
  -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=1.28" \
  -map 0:v -map 1:a -c:v libx264 -pix_fmt yuv420p -crf 30 -bf 3 -g 32 \
  -c:a aac -b:a 64k -metadata:s:a:0 language=eng -movflags +faststart av.mp4
```

The clip contains 32 video frames, including reordered H.264 frames, and 61,440 mono samples after AAC priming. Its duration is 1.28 seconds. The intentionally invalid `corrupt.mp4` contains plain text. Tests use the checked-in fixtures, so running them requires no encoder or command-line tools.

Generate the 250 ms audio-only fixture with `ffmpeg -f lavfi -i "sine=frequency=660:sample_rate=8000:duration=0.25" -c:a pcm_s16le tone.wav`. The external playlist references the valid MP4 so the test fails if the reader follows that reference.
