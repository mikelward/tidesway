"""swaybg: tidesway runs it only for an output with a background. sway runs
one at every config load, with no arguments where no output has one, and it
stays up as a child of the compositor for the whole session: in tide's
session that's a stray in the compositor's unit, beside the wallpaper tide's
shell draws. A fake swaybg on PATH says what it was run with."""

import os
import select
import tempfile
import time
import unittest

import tidesway  # noqa: F401  (sets up harness)
from harness import RUN_COMMAND, TIMEOUT, TidewmTest

FAKE = """#!/bin/sh
printf 'swaybg%s\\n' "${*:+ $*}" > "$SWAYBG_FIFO"
"""
BACKGROUND = "output * bg #102030 solid_color"


class SwaybgHelpers(TidewmTest):
    """Helpers, with no tests of their own."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="tidesway-swaybg-")
        self.addCleanup(tmp.cleanup)
        bin_dir = os.path.join(tmp.name, "bin")
        os.mkdir(bin_dir)
        fake = os.path.join(bin_dir, "swaybg")
        with open(fake, "w") as f:
            f.write(FAKE)
        os.chmod(fake, 0o755)
        fifo = os.path.join(tmp.name, "swaybg.fifo")
        os.mkfifo(fifo)
        # Opened to write too, so the fake's open never waits for a reader
        # and a read never sees the end of the pipe
        self.reader = os.open(fifo, os.O_RDWR | os.O_NONBLOCK)
        self.addCleanup(os.close, self.reader)
        self.ENV = {"PATH": bin_dir + os.pathsep + os.environ["PATH"], "SWAYBG_FIFO": fifo}
        super().setUp()

    def runs_until(self, wanted):
        """Every swaybg run, in order, up to and including one with the
        arguments wanted."""
        text = ""
        deadline = time.monotonic() + TIMEOUT
        while wanted not in text.splitlines():
            left = deadline - time.monotonic()
            ready, _, _ = select.select([self.reader], [], [], max(left, 0))
            if not ready:
                self.fail(f"no {wanted!r} in {TIMEOUT}s; swaybg ran: {text.splitlines()}")
            text += os.read(self.reader, 4096).decode()
        return text.splitlines()


class NoBackgroundTest(SwaybgHelpers):
    def test_swaybg_runs_only_once_an_output_has_a_background(self):
        reply = self.connect().request(RUN_COMMAND, BACKGROUND)
        self.assertEqual(reply, [{"success": True}])
        self.assertEqual(self.runs_until("swaybg -o * -c #102030"), ["swaybg -o * -c #102030"])

    def test_a_reload_with_no_background_runs_no_swaybg(self):
        self.wm.write_config("")
        reply = self.connect().request(RUN_COMMAND, "reload")
        self.assertEqual(reply, [{"success": True}])
        self.connect().request(RUN_COMMAND, BACKGROUND)
        self.assertEqual(self.runs_until("swaybg -o * -c #102030"), ["swaybg -o * -c #102030"])


class BackgroundTest(SwaybgHelpers):
    CONFIG = BACKGROUND + "\n"

    def test_an_output_with_a_background_in_the_config_runs_swaybg(self):
        self.assertEqual(self.runs_until("swaybg -o * -c #102030"), ["swaybg -o * -c #102030"])


if __name__ == "__main__":
    unittest.main()
