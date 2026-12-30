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


def includes_feature(sha, before):
    # A push may contain multiple commits, including a merge or a final fix.
    if before and before.strip("0"):
        revision = f"{before}..{sha}"
    else:
        # New branches and manual builds have no previous push boundary.
        revision = f"{sha}^!"
    subjects = subprocess.check_output(
        ["git", "log", "--format=%s", revision, "--"], text=True, encoding="utf-8"
    )
    return any(re.match(r"^feat(?:\([^)]+\))?!?:\s+\S", subject, re.IGNORECASE)
               for subject in subjects.splitlines())


def next_tag(tags, sha, branch, run_id, minimum=(0, 1, 0), *, feature=False):
    versions = {}
    for tag, target in tags.items():
        if branch != "main" and target == sha and tag.endswith(f"-dev.{run_id}"):
            return tag
        match = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", tag)
        if match:
            versions[tuple(map(int, match.groups()))] = target

    major, minor, patch = max(versions, default=(0, 1, -1))
    bump = (major, minor + 1, 0) if feature and versions else (major, minor, patch + 1)
    candidate = max(minimum, bump)
    if branch != "main":
        major, minor, patch = candidate
        return f"v{major}.{minor}.{patch}-dev.{run_id}"
    existing = [version for version, target in versions.items() if target == sha]
    if existing:
        major, minor, patch = max(existing)
    else:
        major, minor, patch = candidate
    return f"v{major}.{minor}.{patch}"


def tag_push(sha, branch, run_id, minimum=(0, 1, 0), *, feature=False):
    for attempt in range(5):
        tags = remote_tags()
        tag = next_tag(tags, sha, branch, run_id, minimum, feature=feature)
        if tags.get(tag) == sha:
            return tag
        # Concurrent pushes can choose the same patch. Re-read the remote on conflict.
        result = subprocess.run(["git", "push", "origin", f"{sha}:refs/tags/{tag}"])
        if result.returncode == 0:
            return tag
        if attempt == 4 or branch != "main":
            result.check_returncode()


def project_version():
    project = (Path(__file__).resolve().parents[1] / "CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r"project\(Kadrio\s+VERSION\s+(\d+)\.(\d+)\.(\d+)\b", project)
    if not version:
        raise SystemExit("Missing Kadrio project version")
    return tuple(map(int, version.groups()))


if __name__ == "__main__":
    sha = os.environ["GITHUB_SHA"]
    tag = tag_push(sha, os.environ["GITHUB_REF_NAME"], os.environ["GITHUB_RUN_ID"],
                   project_version(), feature=includes_feature(sha, os.environ.get("PUSH_BEFORE")))
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        print(f"tag={tag}", file=output)
