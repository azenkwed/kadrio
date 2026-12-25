"""Check the staged edition and record exactly which files will ship."""
import hashlib
from pathlib import Path
import shutil
import sys

root = Path(sys.argv[1])
edition = sys.argv[2]
if edition not in ("basic", "pro") or not root.is_dir():
    raise SystemExit("Expected a staging directory and basic or pro")

files = [p for p in root.rglob("*") if p.is_file()]
tools = [p for p in files if p.stem.lower() in {"ffmpeg", "ffprobe", "ffplay", "kadrio-ffmpeg"}]
if edition == "basic":
    forbidden = tools + [p for p in files if p.name.lower() in {
        "convertdialog.qml", "pro.qml", "kadrio pro", "kadrio pro.exe"}]
    if forbidden:
        raise SystemExit(f"Unexpected Basic content {forbidden}")
elif len(tools) != 1 or tools[0].stem.lower() != "kadrio-ffmpeg":
    raise SystemExit(f"Unexpected Pro tools {tools}")

notice = root / "THIRD_PARTY.md"
shutil.copyfile(Path(__file__).with_name(notice.name), notice)
manifest = root / "SHA256SUMS"
with manifest.open("w", encoding="utf-8", newline="\n") as out:
    for path in sorted(set(files + [notice]) - {manifest}):
        with path.open("rb") as source:
            digest = hashlib.sha256()
            for chunk in iter(lambda: source.read(1024 * 1024), b""):
                digest.update(chunk)
        print(digest.hexdigest(), path.relative_to(root).as_posix(), sep="  ", file=out)
