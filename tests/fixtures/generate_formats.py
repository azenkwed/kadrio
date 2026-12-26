"""Regenerate short compatibility clips from synthetic video and audio."""
from pathlib import Path
import subprocess

root = Path(__file__).parent / "formats"
root.mkdir(exist_ok=True)
subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                "color=blue:s=1280x720:r=25:d=1", "-c:v", "ffv1",
                str(root / "software.mkv")], check=True)
for extension, codec in {
    "flv": "flv", "nut": "mpeg4", "avi": "mpeg4", "ts": "mpeg2video",
    "mpg": "mpeg2video", "wmv": "wmv2", "webm": "libvpx-vp9", "ogv": "libtheora",
}.items():
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                    "testsrc2=s=96x64:r=25:d=1", "-c:v", codec, "-g", "5",
                    str(root / f"picture.{extension}")], check=True)

for extension, codec in {
    "aiff": "pcm_s16be", "caf": "pcm_s16le", "wv": "wavpack", "ac3": "ac3",
    "eac3": "eac3", "mp3": "libmp3lame", "aac": "aac", "ogg": "libvorbis",
    "opus": "libopus", "flac": "flac", "wma": "wmav2", "m4a": "aac",
}.items():
    channels = {"ac3": 6, "flac": 8, "wv": 2}.get(extension, 1)
    rate = 48000 if extension in ("opus", "ac3", "eac3", "wv") else 44100
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                    f"sine=r={rate}:d=1", "-c:a", codec, "-ac", str(channels),
                    str(root / f"tone.{extension}")], check=True)
