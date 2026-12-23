"""Generate a small PGS display and clear command without an external encoder."""

from pathlib import Path
from struct import pack
from subprocess import check_output


def segment(time, kind, payload):
    return b"PG" + pack(">IIBH", time * 90, 0, kind, len(payload)) + payload


def composition(number, count):
    return pack(">HHBHBBBB", 1280, 720, 0x10, number, 0x80 if not number else 0, 0, 0, count)


# A white bar at (580, 600) from 100 to 700 ms on a transparent canvas.
pixels = bytes([0, 0xC0, 120, 1, 0, 0]) * 40
data = b"".join([
    segment(100, 0x16, composition(0, 1) + pack(">HBBHH", 0, 0, 0, 580, 600)),
    segment(100, 0x17, pack(">BBHHHH", 1, 0, 580, 600, 120, 40)),
    segment(100, 0x14, bytes([0, 0, 0, 16, 128, 128, 0, 1, 235, 128, 128, 255])),
    segment(100, 0x15, pack(">HBB", 0, 0, 0xC0) + (4 + len(pixels)).to_bytes(3, "big")
            + pack(">HH", 120, 40) + pixels),
    segment(100, 0x80, b""),
    segment(700, 0x16, composition(1, 0)),
    segment(700, 0x80, b""),
])
Path(__file__).with_name("bar.sup").write_bytes(data)

# FFmpeg 6 stops decoding an 8-bit DVB object if its row fills the region
# before the two-byte end marker. Leave two transparent columns on the right.
movie = check_output([
    "ffmpeg", "-v", "error", "-i", "rotated-vfr.mp4", "-fix_sub_duration",
    "-canvas_size", "1280x720", "-i", "bar.sup", "-map", "0:v", "-map", "1:s",
    "-map", "1:s", "-c:v", "copy", "-c:s:0", "dvdsub", "-c:s:1", "dvbsub",
    "-write_crc32", "0", "-f", "matroska", "pipe:1",
], cwd=Path(__file__).parent)
region = bytes.fromhex("0f 11 0001 0010 00 07 0078 0028")
if movie.count(region) != 1:
    raise ValueError("Unexpected DVB region header")
movie = movie.replace(region, region[:-4] + pack(">HH", 122, 40))
Path(__file__).with_name("disc-subs.mkv").write_bytes(movie)
