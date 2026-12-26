import json
import unittest
from pathlib import Path

from scripts.capture_ffmpeg_capabilities import playback_inventory


class PlaybackInventory(unittest.TestCase):
    def test_windows_baseline_separates_local_formats_from_network_and_nested_inputs(self):
        baseline = Path(__file__).resolve().parents[1] / "docs/ffplay-parity/manifests/windows-x64.json"
        manifest = json.loads(baseline.read_text(encoding="utf-8"))
        inventory = playback_inventory(manifest["ffmpeg"]["capabilities"])
        self.assertIn("matroska,webm", inventory["local_demuxers"])
        self.assertIn("wv", inventory["local_demuxers"])
        self.assertIn("hls", inventory["outside_local_allowlist"])
        self.assertIn("concat", inventory["outside_local_allowlist"])
        self.assertIn("h264", inventory["decoder_candidates"]["video"])
        self.assertIn("aac", inventory["decoder_candidates"]["audio"])

    def test_missing_aliases_are_visible_on_a_reduced_build(self):
        inventory = playback_inventory({
            "-demuxers": {"output": " D  matroska,webm  Matroska / WebM"},
            "-decoders": {"output": " V....D vp9  VP9 video"},
        })
        self.assertIn("wav", inventory["missing_local_aliases"])
        self.assertNotIn("webm", inventory["missing_local_aliases"])
        self.assertEqual(inventory["decoder_candidates"]["audio"], [])
