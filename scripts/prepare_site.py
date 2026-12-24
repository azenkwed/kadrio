"""Stage the six Desktop artifacts for local preview and GitHub Pages."""

import hashlib
import os
from pathlib import Path
import re
import shutil
import sys
import tarfile
import zipfile


def assemble(source, version=None):
    root = Path(__file__).resolve().parents[1] / "site" / "builds"
    index = root.parent / "index.html"
    html = index.read_text(encoding="utf-8")
    release = r"[0-9]+\.[0-9]+\.[0-9]+"
    marker = "<!--version-->"
    current = re.search(marker + release, html)
    if not current:
        raise ValueError("Could not determine the current site version")
    version = version or "v" + current.group().removeprefix(marker)
    if not re.fullmatch("v" + release, version):
        raise ValueError(f"Invalid release tag: {version}")
    html = re.sub(marker + release, marker + version[1:], html)
    checksums = []
    for system in ("Windows", "macOS", "Linux"):
        directory = root / system.lower()
        directory.mkdir(parents=True, exist_ok=True)
        for edition in ("basic", "pro"):
            name = f"kadrio-{system}-{version}-{edition}"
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
            path = destination.relative_to(root).as_posix()
            checksums.append(f"{digest}  {path}")
            link = f'href="builds/{path}"'
            pattern = re.escape(link).replace(re.escape(version), "v" + release)
            html, count = re.subn(pattern, link, html)
            if count != 1:
                raise ValueError(f"Expected one {system} {edition} download link")
            print(f"{destination.name}  {destination.stat().st_size:,} bytes")
    (root / "SHA256SUMS").write_text("\n".join(checksums) + "\n", encoding="ascii", newline="\n")
    index.write_text(html, encoding="utf-8")


if __name__ == "__main__":
    assemble(Path(sys.argv[1]), os.environ.get("TAG"))
