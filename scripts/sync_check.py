"""Generate the ten-minute reference or score a synchronized screen/audio capture."""
import argparse
import math
import re
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("mode", choices=["generate", "score"])
parser.add_argument("file")
parser.add_argument("--ffmpeg", default="ffmpeg")
args = parser.parse_args()
command = [args.ffmpeg, "-nostdin", "-hide_banner", "-n"]
if args.mode == "generate":
    subprocess.run(command + [
        "-v", "error", "-f", "lavfi", "-i",
        "color=black:s=1920x1080:r=30:d=600,drawbox=w=iw:h=ih:color=white:t=fill:enable='eq(mod(n,60),30)'",
        "-f", "lavfi", "-i",
        "aevalsrc='if(lt(mod(t+1,2),0.04),0.6*sin(2*PI*1000*t),0)':s=48000:d=600",
        "-threads", "3", "-c:v", "mpeg4", "-q:v", "3", "-c:a", "pcm_s16le", args.file
    ], check=True)
else:
    # Use one input timeline for both streams so capture offsets survive.
    result = subprocess.run(command + [
        "-i", args.file, "-vf", "scale=64:36,blackdetect=d=0.5:pix_th=0.25:pic_th=0.85,metadata=print:key=lavfi.black_end",
        "-af", "silencedetect=n=-30dB:d=0.5,ametadata=print:key=lavfi.silence_end", "-f", "null", "-"
    ], check=True, stderr=subprocess.PIPE, text=True)
    def events(key):
        return [float(v) for v in re.findall("lavfi[.]" + key + r"=([0-9.]+)", result.stderr)]
    flashes = events("black_end")
    clicks = events("silence_end")
    if len(flashes) != 300 or len(clicks) != 300:
        raise SystemExit(f"Invalid capture, found {len(flashes)} flashes and {len(clicks)} clicks. Expected 300 each.")
    errors = sorted(abs(a - v) * 1000 for a, v in zip(clicks[1:], flashes[1:]))
    p95 = errors[math.ceil(0.95 * len(errors)) - 1]
    print(f"{len(errors)} pairs after startup, p95 {p95:.2f} ms, maximum {errors[-1]:.2f} ms")
    raise SystemExit(int(p95 > 50))
