import subprocess
import unittest
from unittest.mock import patch

from scripts.tag_push import next_tag, remote_tags, tag_push


class VersionTags(unittest.TestCase):
    def test_project_version_starts_a_new_minor_release_once(self):
        tags = {"v0.1.51": "a"}
        self.assertEqual(next_tag(tags, "b", "main", "1", (0, 2, 0)), "v0.2.0")
        tags["v0.2.0"] = "b"
        self.assertEqual(next_tag(tags, "c", "main", "2", (0, 2, 0)), "v0.2.1")
        self.assertEqual(next_tag(tags, "a", "main", "3", (0, 2, 0)), "v0.1.51")

    def test_patch_order_is_numeric_and_ignores_previews(self):
        self.assertEqual(next_tag({}, "a", "main", "1"), "v0.1.0")
        tags = {"v1.2.9": "a", "v1.2.10": "b", "v2.0.0-dev.3": "c", "latest": "d"}
        self.assertEqual(next_tag(tags, "e", "main", "4"), "v1.2.11")
        self.assertEqual(next_tag(tags, "a", "main", "1"), "v1.2.9")

    def test_annotated_tag_uses_commit(self):
        refs = "object\trefs/tags/v0.1.0\ncommit\trefs/tags/v0.1.0^{}\n"
        with patch("subprocess.check_output", return_value=refs):
            self.assertEqual(remote_tags(), {"v0.1.0": "commit"})

    def test_branch_rerun_preserves_development_tag(self):
        tag = next_tag({"v0.1.0": "a"}, "b", "feature/player", "15")
        self.assertEqual(tag, "v0.1.1-dev.15")
        tags = {tag: "b", "v0.1.1": "c"}
        self.assertEqual(next_tag(tags, "b", "feature/player", "15"), tag)
        self.assertEqual(next_tag(tags, "b", "main", "16"), "v0.1.2")

    def test_parallel_push_never_overwrites_a_tag(self):
        competing = [{}, {"v0.1.0": "other"}]
        with patch("scripts.tag_push.remote_tags", side_effect=competing), \
                patch("subprocess.run") as push:
            push.side_effect = [subprocess.CompletedProcess([], code) for code in (1, 0)]
            self.assertEqual(tag_push("mine", "main", "2"), "v0.1.1")
            push.assert_called_with(["git", "push", "origin", "mine:refs/tags/v0.1.1"])
