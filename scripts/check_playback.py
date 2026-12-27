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
                             "audio": {"aac", "ac3", "flac", "opus"}}.items():
            missing = codecs.difference(inventory["decoder_candidates"][kind])
            if missing:
                raise SystemExit(f"Missing {kind} fixture decoders: {sorted(missing)}")
    fixtures = Path(__file__).resolve().parents[1] / "tests/fixtures"
    env = dict(os.environ, KADRIO_CHECK_VIDEO="1",
               QT_QUICK_BACKEND="software", QT_FORCE_STDERR_LOGGING="1")
    for key in ("QT_PLUGIN_PATH", "QML_IMPORT_PATH", "QML2_IMPORT_PATH", "LD_LIBRARY_PATH"):
        env.pop(key, None)
    for name in ("hd.mp4", "formats/software.mkv", "formats/picture.webm",
                 "angles.mp4", "tracks.mp4", "corrupt.mp4"):
        print(f"Checking {name}", flush=True)
        result = subprocess.run([executable, fixtures / name], env=env, timeout=30)
        expected = 2 if name == "corrupt.mp4" else 0
        if result.returncode != expected:
            raise SystemExit(f"{name}: expected {expected}, got {result.returncode}")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(strict=True))
