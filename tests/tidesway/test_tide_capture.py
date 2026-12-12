"""Output capture with `no_screen_share` (tide SPEC §12): layer surfaces
whose namespace is listed by `no_screen_share` show black in output
captures while other layer surfaces (like the bar) and windows stay
visible, including at fractional scale and on rotated outputs."""

import os
import select
import subprocess
import unittest

import tidesway  # noqa: F401  (sets up harness)
from harness import EVENT_WINDOW, GET_OUTPUTS, ROOT, TIMEOUT, TidewmTest

CAPTURE = os.path.join(ROOT, "tests", "capture")
LAUNCHER = os.path.join(ROOT, "tests", "launcher")


class CaptureBase(TidewmTest):
    def start_layer(self, *args):
        proc = subprocess.Popen(
            [LAUNCHER, *args],
            env=self.wm.env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )
        self.wm.clients.append(proc)
        self.addCleanup(proc.stdout.close)
        self.assertTrue(select.select([proc.stdout], [], [], TIMEOUT)[0], "layer said nothing")
        self.assertEqual(proc.stdout.readline(), b"open\n")
        return proc

    def close_layer(self, proc):
        proc.stdin.write(b"close\n")
        proc.stdin.flush()
        self.assertTrue(select.select([proc.stdout], [], [], TIMEOUT)[0], "layer did not close")
        self.assertEqual(proc.stdout.readline(), b"closed\n")

    def pixels(self, *points):
        args = [f"{x},{y}" for x, y in points]
        out = subprocess.run(
            [CAPTURE, "pixels", *args],
            env=self.wm.env,
            check=True,
            capture_output=True,
            timeout=TIMEOUT,
        ).stdout.decode().strip()
        return out.split()


class NoScreenShareTest(CaptureBase):
    CONFIG = (
        "default_border none\n"
        "no_screen_share launcher\n"
        "no_screen_share notification\n"
    )

    def test_hidden_layers_black_out_while_bar_and_window_stay_visible(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.open_window(ipc, "test.app")

        bar = self.start_layer("bar")
        launcher = self.start_layer()
        notif = self.start_layer("notification")

        output, = self.connect().request(GET_OUTPUTS)
        w = output["rect"]["width"]
        h = output["rect"]["height"]

        # bar: top strip (y=15, x=50) -> visible (996633)
        # launcher: centered 200x100 (w//2, h//2) -> blacked out (000000)
        # notification: top-right 200x100 (w-50, 50) -> blacked out (000000)
        # window: bottom-left area (50, h-50) -> visible (336699)
        bar_px, launcher_px, notif_px, win_px = self.pixels(
            (50, 15),
            (w // 2, h // 2),
            (w - 50, 50),
            (50, h - 50),
        )
        self.assertEqual(bar_px, "996633")
        self.assertEqual(launcher_px, "000000")
        self.assertEqual(notif_px, "000000")
        self.assertEqual(win_px, "336699")

        # Closing the hidden launcher reveals the window underneath again
        self.close_layer(launcher)
        center_px, = self.pixels((w // 2, h // 2))
        self.assertEqual(center_px, "336699")

        self.close_layer(notif)
        self.close_layer(bar)

    def test_hidden_layer_blacks_out_at_fractional_scale(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.command(self.connect(), "output * scale 1.5")
        self.open_window(ipc, "test.app")

        launcher = self.start_layer()
        output, = self.connect().request(GET_OUTPUTS)
        phys_w = output["current_mode"]["width"]
        phys_h = output["current_mode"]["height"]

        # Center of output (inside hidden launcher) is blacked out;
        # bottom-left (outside launcher) stays the window's color.
        center_px, corner_px = self.pixels((phys_w // 2, phys_h // 2), (30, phys_h - 30))
        self.assertEqual(center_px, "000000")
        self.assertEqual(corner_px, "336699")

        self.close_layer(launcher)

    def test_hidden_layer_blacks_out_on_rotated_output(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.command(self.connect(), "output * transform 90")
        self.open_window(ipc, "test.app")

        notif = self.start_layer("notification")
        output, = self.connect().request(GET_OUTPUTS)
        phys_w = output["current_mode"]["width"]
        phys_h = output["current_mode"]["height"]
        # Sample all four corners (50 px inset) in physical buffer pixels:
        # none should show the hidden notification's 996633 color, and exactly
        # one should be blacked out (000000) while the other three show 336699.
        corners = self.pixels(
            (50, 50),
            (phys_w - 50, 50),
            (50, phys_h - 50),
            (phys_w - 50, phys_h - 50),
        )
        self.assertNotIn("996633", corners)
        self.assertEqual(corners.count("000000"), 1, corners)
        self.assertEqual(corners.count("336699"), 3, corners)

        self.close_layer(notif)

    def test_reload_clears_removed_no_screen_share_namespace(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.open_window(ipc, "test.app")
        launcher = self.start_layer()
        output, = self.connect().request(GET_OUTPUTS)
        cx, cy = output["rect"]["width"] // 2, output["rect"]["height"] // 2
        self.assertEqual(self.pixels((cx, cy)), ["000000"])

        # Remove no_screen_share launcher from config and reload
        with open(self.wm.config_path, "w") as f:
            f.write("default_border none\n")
        self.command(self.connect(), "reload")
        self.assertEqual(self.pixels((cx, cy)), ["996633"])
        self.close_layer(launcher)


class NoScreenSharePopupTest(CaptureBase):
    CONFIG = (
        "default_border none\n"
        "no_screen_share center\n"
    )

    def test_hidden_layer_popup_is_also_blacked_out(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.open_window(ipc, "test.app")

        proc = subprocess.Popen(
            [LAUNCHER, "menu"],
            env=self.wm.env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )
        self.wm.clients.append(proc)
        self.addCleanup(proc.stdout.close)
        # "menu" prints "open" then "grabbing" once mapped
        self.assertTrue(select.select([proc.stdout], [], [], TIMEOUT)[0], "menu said nothing")
        self.assertEqual(proc.stdout.readline(), b"open\n")

        output, = self.connect().request(GET_OUTPUTS)
        w = output["rect"]["width"]
        # center is 200x100 at top-right; its 50x50 popup sits at its top-left (w-200, 0)
        popup_px, body_px = self.pixels((w - 175, 25), (w - 50, 50))
        self.assertEqual(popup_px, "000000")
        self.assertEqual(body_px, "000000")


class NoScreenShareConfigTest(TidewmTest):
    """no_screen_share validates its argument count."""

    def test_no_screen_share_requires_one_namespace(self):
        from harness import RUN_COMMAND
        reply = self.connect().request(RUN_COMMAND, "no_screen_share")
        self.assertFalse(reply[0]["success"])
        reply = self.connect().request(RUN_COMMAND, "no_screen_share a b")
        self.assertFalse(reply[0]["success"])


if __name__ == "__main__":
    unittest.main()
