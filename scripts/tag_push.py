"""Assign a version to a branch tip without moving any existing tags."""

import os
import re
import subprocess
from pathlib import Path


def remote_tags():
    refs = subprocess.check_output(["git", "ls-remote", "--tags", "origin"], text=True)
    tags = {}
    for line in refs.splitlines():
        target, ref = line.split()
        # Annotated tags include a second entry pointing at the tagged commit.
        tags[ref.removeprefix("refs/tags/").removesuffix("^{}")] = target
    return tags


def next_tag(tags, sha, branch, run_id, minimum=(0, 1, 0)):
    versions = {}
    for tag, target in tags.items():
        if branch != "main" and target == sha and tag.endswith(f"-dev.{run_id}"):
            return tag
        match = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", tag)
        if match:
            versions[tuple(map(int, match.groups()))] = target

    major, minor, patch = max(versions, default=(0, 1, -1))
    if branch != "main":
        return f"v{major}.{minor}.{patch + 1}-dev.{run_id}"
    existing = [version for version, target in versions.items() if target == sha]
    if existing:
        major, minor, patch = max(existing)
    else:
        major, minor, patch = max(minimum, (major, minor, patch + 1))
    return f"v{major}.{minor}.{patch}"


def tag_push(sha, branch, run_id, minimum=(0, 1, 0)):
    for attempt in range(5):
        tags = remote_tags()
        tag = next_tag(tags, sha, branch, run_id, minimum)
        if tags.get(tag) == sha:
            return tag
        # Concurrent pushes can choose the same patch. Re-read the remote on conflict.
        result = subprocess.run(["git", "push", "origin", f"{sha}:refs/tags/{tag}"])
        if result.returncode == 0:
            return tag
        if attempt == 4 or branch != "main":
            result.check_returncode()


if __name__ == "__main__":
    project = Path("CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r"project\(Kadrio\s+VERSION\s+(\d+)\.(\d+)\.(\d+)\b", project)
    if not version:
        raise SystemExit("Missing Kadrio project version")
    tag = tag_push(os.environ["GITHUB_SHA"], os.environ["GITHUB_REF_NAME"],
                   os.environ["GITHUB_RUN_ID"], tuple(map(int, version.groups())))
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        print(f"tag={tag}", file=output)
