"""Generate a small PGS display and clear command without an external encoder."""

from pathlib import Path
from struct import pack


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
