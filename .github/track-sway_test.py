"""Unit tests for .github/track-sway."""

import importlib.machinery
import importlib.util
import os
import unittest

SCRIPT = os.path.join(os.path.dirname(__file__), "track-sway")
spec = importlib.util.spec_from_loader("track_sway", importlib.machinery.SourceFileLoader("track_sway", SCRIPT))
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


class TrackSwayTest(unittest.TestCase):
    def test_parse_meson(self):
        sample = """
project(
    'sway',
    'c',
    version: '1.12',
)
RELEASE_BASE = '88869399f421d9180dd8b6ed0b5a1f4a3585d252'
"""
        self.assertEqual(
            mod.parse_meson(sample),
            ("1.12", "88869399f421d9180dd8b6ed0b5a1f4a3585d252"),
        )
        with self.assertRaises(ValueError):
            mod.parse_meson("project('sway')")

    def test_parse_version_and_release_branch(self):
        self.assertEqual(mod.parse_version("1.12"), (1, 12, 0))
        self.assertEqual(mod.parse_version("1.12.1"), (1, 12, 1))
        self.assertIsNone(mod.parse_version("1.13-rc1"))
        self.assertIsNone(mod.parse_version("v1.12.0-tide.1"))
        self.assertEqual(mod.release_branch("1.12"), "v1.12")
        self.assertEqual(mod.release_branch("1.12.3"), "v1.12")

    def test_newer_tags_filters_and_sorts(self):
        tags = ["1.11", "1.12", "1.12.1", "1.13-rc1", "1.13", "1.12.2"]
        self.assertEqual(mod.newer_tags(tags, "1.12"), ["1.13", "1.12.2", "1.12.1"])
        self.assertEqual(mod.newer_tags(["1.11", "1.12", "1.13-rc1"], "1.12"), [])

    def test_unpicked_commits_filters_by_trailer_and_subject(self):
        upstream = [
            {
                "sha": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                "commit": {"message": "Fix crash on output unplug\n\nDetails"},
                "html_url": "https://github.com/swaywm/sway/commit/aaaa",
            },
            {
                "sha": "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
                "commit": {"message": "Fix keyboard repeat"},
                "html_url": "https://github.com/swaywm/sway/commit/bbbb",
            },
            {
                "sha": "cccccccccccccccccccccccccccccccccccccccc",
                "commit": {"message": "Fix focus on unmap"},
                "html_url": "https://github.com/swaywm/sway/commit/cccc",
            },
        ]
        local_log = (
            "Fix something else\n"
            "(cherry picked from commit aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa)\n\n"
            "Fix keyboard repeat\n"
        )
        self.assertEqual(
            mod.unpicked_commits(upstream, local_log),
            [{
                "sha": "cccccccccccccccccccccccccccccccccccccccc",
                "subject": "Fix focus on unmap",
                "url": "https://github.com/swaywm/sway/commit/cccc",
            }],
        )

    def test_pick_issue_prefers_open_over_closed(self):
        title = "sway v1.12 has new commits past 1.12"
        issues = [
            {"number": 1, "title": title, "state": "CLOSED"},
            {"number": 2, "title": title, "state": "OPEN"},
        ]
        self.assertEqual(mod.pick_issue(issues, title)["number"], 2)
        self.assertEqual(mod.pick_issue([issues[0]], title)["number"], 1)
        self.assertIsNone(mod.pick_issue([{"number": 3, "title": "other", "state": "OPEN"}], title))


if __name__ == "__main__":
    unittest.main()
