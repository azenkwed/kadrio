import subprocess
import unittest
from unittest.mock import patch

from scripts.tag_push import includes_feature, next_tag, project_version, remote_tags, tag_push


class VersionTags(unittest.TestCase):
    def test_project_version_starts_a_new_minor_release_once(self):
        tags = {"v0.1.51": "a"}
        self.assertEqual(next_tag(tags, "b", "main", "1", (0, 2, 0)), "v0.2.0")
        tags["v0.2.0"] = "b"
        self.assertEqual(next_tag(tags, "c", "main", "2", (0, 2, 0)), "v0.2.1")
        self.assertEqual(next_tag(tags, "a", "main", "3", (0, 2, 0)), "v0.1.51")

    def test_milestone_applies_to_stable_and_development_builds(self):
        tags = {"v0.2.60": "previous"}
        minimum = project_version()
        self.assertGreaterEqual(minimum, (0, 5, 0))
        version = "v%d.%d.%d" % minimum
        self.assertEqual(next_tag(tags, "new", "preview", "1", minimum), version + "-dev.1")
        self.assertEqual(next_tag(tags, "new", "main", "2", minimum), version)
        tags[version] = "new"
        self.assertEqual(next_tag(tags, "new", "main", "3", minimum), version)
        self.assertEqual(next_tag(tags, "previous", "main", "4", minimum), "v0.2.60")
        major, minor, patch_number = minimum
        self.assertEqual(next_tag(tags, "later", "main", "5", minimum),
                         f"v{major}.{minor}.{patch_number + 1}")

    def test_feature_push_increments_minor_once_and_resets_patch(self):
        tags = {"v0.5.12": "old"}
        self.assertEqual(next_tag(tags, "fix", "main", "1"), "v0.5.13")
        self.assertEqual(next_tag(tags, "new", "main", "2", feature=True), "v0.6.0")
        self.assertEqual(next_tag(tags, "new", "dev", "2", feature=True), "v0.6.0-dev.2")
        tags["v0.6.0"] = "new"
        self.assertEqual(next_tag(tags, "new", "main", "3", feature=True), "v0.6.0")
        self.assertEqual(next_tag(tags, "fix", "main", "4"), "v0.6.1")

    def test_feature_anywhere_in_push_beats_fixes(self):
        with patch("subprocess.check_output", return_value="fix: typo\nfeat(player): Add zoom\n") as log:
            self.assertTrue(includes_feature("new", "old"))
            self.assertIn("old..new", log.call_args.args[0])
        for subject in ("feat: Add timer", "Feat(ui)!: Replace menu", "fix: mention feat: in docs",
                        "Update title", "docs: Guide", "test: New check"):
            with self.subTest(subject=subject), patch("subprocess.check_output", return_value=subject) as log:
                self.assertEqual(includes_feature("new", "0" * 40), subject.lower().startswith("feat"))
                self.assertIn("new^!", log.call_args.args[0])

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
