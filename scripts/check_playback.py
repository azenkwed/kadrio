"""Exercise the installed Qt player with synthetic local media."""

import json
import os
from pathlib import Path
import subprocess
import sys


def main(executable):
    if len(sys.argv) > 2:
        inventory = json.loads(Path(sys.argv[2]).read_text(encoding="utf-8"))["playback_inventory"]
        print("Local demuxers:", inventory["local_demuxers"])
        print("Missing aliases:", inventory["missing_local_aliases"])
        for kind, codecs in {"video": {"h264", "mpeg4", "vp9", "ffv1"},
                             "audio": {"aac", "ac3", "flac", "opus", "eac3", "wavpack",
                                       "pcm_s16le", "pcm_s16be"}}.items():
            missing = codecs.difference(inventory["decoder_candidates"][kind])
            if missing:
                raise SystemExit(f"Missing {kind} fixture decoders: {sorted(missing)}")
    fixtures = Path(__file__).resolve().parents[1] / "tests/fixtures"
    env = dict(os.environ, QT_QUICK_BACKEND="software", QT_FORCE_STDERR_LOGGING="1")
    for key in ("QT_PLUGIN_PATH", "QML_IMPORT_PATH", "QML2_IMPORT_PATH", "LD_LIBRARY_PATH"):
        env.pop(key, None)
    cases = {
        "hd.mp4": "video",
        "formats/software.mkv": "video",
        "angles.mp4": "angles",
        "tracks.mp4": "tracks",
        "tone.wav": "audio-0",
        "corrupt.mp4": "reject",
        "external.ffconcat": "reject",
    }
    for extension in ("avi", "flv", "mpg", "nut", "ogv", "ts", "webm", "wmv"):
        cases[f"formats/picture.{extension}"] = "video"
    for extension in ("aac", "ac3", "aiff", "caf", "eac3", "flac", "m4a",
                      "mp3", "ogg", "opus", "wma", "wv"):
        channels = {"ac3": 6, "flac": 8}.get(extension, 0)
        cases[f"formats/tone.{extension}"] = f"audio-{channels}"
    for name, check in cases.items():
        print(f"Checking {name}", flush=True)
        env["KADRIO_CHECK_VIDEO"] = check
        result = subprocess.run([executable, fixtures / name], env=env, timeout=30)
        expected = 2 if check == "reject" else 0
        if result.returncode != expected:
            raise SystemExit(f"{name}: expected {expected}, got {result.returncode}")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(strict=True))
