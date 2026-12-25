#!/usr/bin/env python3
"""Capture the exact FFmpeg/FFplay build capabilities used for a Kadrio release."""

import argparse
import hashlib
import json
import platform
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path


def resolve_program(value):
    if not value:
        return None
    path = shutil.which(value)
    if path:
        return Path(path).resolve()
    candidate = Path(value).expanduser()
    if candidate.is_file():
        return candidate.resolve()
    raise SystemExit(f"Executable not found: {value}")


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as binary:
        for chunk in iter(lambda: binary.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def capture(executable, options):
    results = {}
    for option in options:
        command = [str(executable), option]
        process = subprocess.run(command, capture_output=True, text=True, errors="replace", check=False)
        combined = process.stdout
        if process.stderr:
            combined += ("\n" if combined and not combined.endswith("\n") else "") + process.stderr
        results[option] = {"exit_code": process.returncode, "output": combined.rstrip()}
        if process.returncode != 0:
            raise SystemExit(f"{executable.name} {option} failed with exit code {process.returncode}")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ffmpeg", default="ffmpeg", help="FFmpeg executable or path")
    parser.add_argument("--ffplay", default="auto", help="FFplay executable/path, or auto (default)")
    parser.add_argument("--output", required=True, help="JSON manifest output path")
    args = parser.parse_args()

    ffmpeg = resolve_program(args.ffmpeg)
    if args.ffplay == "auto":
        ffplay = resolve_program("ffplay") if shutil.which("ffplay") else None
    elif args.ffplay.lower() in {"none", "off"}:
        ffplay = None
    else:
        ffplay = resolve_program(args.ffplay)

    manifest = {
        "schema_version": 1,
        "captured_at_utc": datetime.now(timezone.utc).isoformat(),
        "platform": {"system": platform.system(), "release": platform.release(), "machine": platform.machine()},
        "ffmpeg": {
            "executable": ffmpeg.name,
            "sha256": sha256(ffmpeg),
            "capabilities": capture(ffmpeg, ["-version", "-protocols", "-demuxers", "-decoders", "-encoders", "-muxers", "-filters"]),
        },
    }
    if ffplay:
        manifest["ffplay"] = {
            "executable": ffplay.name,
            "sha256": sha256(ffplay),
            "capabilities": capture(ffplay, ["-version", "-protocols"]),
        }
    else:
        manifest["ffplay"] = None

    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print("Wrote {} (FFmpeg {})".format(output, manifest["ffmpeg"]["sha256"]))
    if not ffplay:
        print("FFplay was not found; FFmpeg capability inventory was captured without a paired FFplay binary.", file=sys.stderr)


if __name__ == "__main__":
    main()
