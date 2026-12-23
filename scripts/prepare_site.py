"""Stage the six Desktop artifacts for local preview and GitHub Pages."""

import hashlib
from pathlib import Path
import shutil
import sys
import tarfile
import zipfile


def assemble(source):
    root = Path(__file__).resolve().parents[1] / "site" / "builds"
    checksums = []
    for system in ("Windows", "macOS", "Linux"):
        directory = root / system.lower()
        directory.mkdir(parents=True, exist_ok=True)
        for edition in ("basic", "pro"):
            name = f"kadrio-{edition}-{system}"
            archive = source / name / (name + (".zip" if system == "Windows" else ".tar.gz"))
            if system == "Windows":
                with zipfile.ZipFile(archive) as package:
                    if package.testzip():
                        raise ValueError(f"Corrupt archive: {archive}")
                    files = package.namelist()
            else:
                with tarfile.open(archive, "r:gz") as package:
                    files = [entry.name for entry in package if entry.isfile()]
            suffix = ".exe" if system == "Windows" else ""
            player = ("Kadrio Pro" if edition == "pro" else "Kadrio") + suffix
            names = {Path(file).name for file in files}
            if player not in names or (("kadrio-ffmpeg" + suffix in names) != (edition == "pro")):
                raise ValueError(f"Incorrect edition contents: {archive}")

            destination = directory / archive.name
            shutil.copyfile(archive, destination)
            with destination.open("rb") as stream:
                digest = hashlib.file_digest(stream, "sha256").hexdigest()
            checksums.append(f"{digest}  {destination.relative_to(root).as_posix()}")
            print(f"{destination.name}  {destination.stat().st_size:,} bytes")
    (root / "SHA256SUMS").write_text("\n".join(checksums) + "\n", encoding="ascii", newline="\n")


if __name__ == "__main__":
    assemble(Path(sys.argv[1]))
