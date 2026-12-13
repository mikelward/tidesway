"""X11 windows in their outputs' own pixels, with xwayland_scaling
disable, as tidewm has them, beyond what tidewm's tests say: each way
across the monitors and back, and from the scratchpad. With no border,
so a window's size is its pixels'."""

import unittest

import tidesway  # noqa: F401  (sets up harness)
from tidesway import NO_BORDER
import test_xwayland as x11  # noqa: E402  (tidewm's, from the checkout)


class OneOutputTest(x11.X11Helpers):
    CONFIG = "xwayland_scaling disable\n" + x11.OUTPUT

    def test_a_drag_in_an_x11_window_is_in_its_pixels(self):
        client, _ = self.open()
        self.sized(client, 800, 600)
        self.pointer(("move", "20", "16"), ("press", "left"),
                     ("move", "60", "40"), ("release", "left"))
        self.assertEqual(self.heard(client, b"button "), b"button 25 20\n")
        self.assertEqual(self.heard(client, b"motion "), b"motion 75 50\n")

    def test_all_of_an_x11_window_is_shown(self):
        # Clipped in the layout's units, its bottom right was cut off
        client, _ = self.open()
        self.sized(client, 800, 600)
        self.assertEqual(self.clicked(client, 600, 450), b"button 750 562\n")


class TwoOutputTest(x11.X11Helpers):
    """A monitor at 1 beside one at 2, as tidewm's TwoOutputTest"""
    OUTPUTS = 2
    CONFIG = NO_BORDER + x11.TwoOutputTest.CONFIG

    def test_a_fixed_size_x11_window_keeps_its_pixels_on_another_monitor(self):
        client = self.wm.open_x11_window("test.x11", "X11", report=True, fixed_size="400x300")
        window = self.opened(client)
        self.sized(client, 400, 300)
        for output, size in [("HEADLESS-1", (400, 300)), ("HEADLESS-2", (200, 150))]:
            self.command(self.connect(), f"[con_id={window['id']}] move to output {output}")
            rect = self.windows()[window["id"]]["rect"]
            self.assertEqual((rect["width"], rect["height"]), size, output)

    def test_a_floating_x11_window_moved_by_direction_keeps_its_pixels(self):
        client = self.wm.open_x11_window("test.x11", "X11", report=True, fixed_size="400x300")
        window = self.opened(client)
        self.sized(client, 400, 300)
        x11.TwoOutputTest.on_the_left(self, window)
        for way, output, size in [("right", "HEADLESS-2", (200, 150)),
                                  ("left", "HEADLESS-1", (400, 300))]:
            self.command(self.connect(), f"[con_id={window['id']}] move {way}")
            moved = self.windows()[window["id"]]
            self.assertEqual((moved["output"], moved["rect"]["width"], moved["rect"]["height"]),
                             (output, *size), way)

    def test_a_floating_x11_window_moved_by_place_keeps_its_pixels(self):
        # As a drag across the monitors moves it
        self.command(self.connect(), "focus output HEADLESS-1")
        client = self.wm.open_x11_window("test.float", "Float", report=True)
        window = self.opened(client)
        self.assertEqual(window["output"], "HEADLESS-1")
        self.command(self.connect(), f"[con_id={window['id']}] move position 900 100")
        rect = self.windows()[window["id"]]["rect"]
        self.assertEqual((rect["width"], rect["height"]), (50, 50))

    def test_a_floating_x11_window_keeps_its_pixels_off_a_disabled_monitor(self):
        self.command(self.connect(), "focus output HEADLESS-2")
        client = self.wm.open_x11_window("test.float", "Float", report=True)
        window = self.opened(client)
        self.assertEqual(window["output"], "HEADLESS-2")
        self.command(self.connect(), "output HEADLESS-2 disable")
        rect = self.windows()[window["id"]]["rect"]
        self.assertEqual((rect["width"], rect["height"]), (100, 100))

    def test_a_floating_x11_window_keeps_its_pixels_from_the_scratchpad(self):
        self.command(self.connect(), "focus output HEADLESS-1")
        client = self.wm.open_x11_window("test.float", "Float", report=True)
        window = self.opened(client)
        self.assertEqual(window["output"], "HEADLESS-1")
        self.command(self.connect(), f"[con_id={window['id']}] move scratchpad")
        self.command(self.connect(), "focus output HEADLESS-2")
        self.command(self.connect(), f"[con_id={window['id']}] scratchpad show")
        shown = self.windows()[window["id"]]
        self.assertEqual(shown["output"], "HEADLESS-2")
        self.assertEqual((shown["rect"]["width"], shown["rect"]["height"]), (50, 50))


class AssignedTest(x11.X11Helpers):
    """A floating X11 window assigned to the monitor at 2, opened with the
    one at 1 focused"""
    OUTPUTS = 2
    CONFIG = NO_BORDER + x11.TwoOutputTest.CONFIG + 'assign [class="^test.float$"] output HEADLESS-2\n'

    def test_an_x11_window_opens_in_the_pixels_of_the_monitor_its_assigned(self):
        self.command(self.connect(), "focus output HEADLESS-1")
        client = self.wm.open_x11_window("test.float", "Float", report=True)
        window = self.opened(client)
        self.assertEqual(window["output"], "HEADLESS-2")
        rect = self.windows()[window["id"]]["rect"]
        self.assertEqual((rect["width"], rect["height"]), (50, 50))


class MovedOutputTest(x11.X11Helpers):
    """Xwayland hears where an output is as it moves"""
    OUTPUTS = 2
    CONFIG = ("output HEADLESS-1 mode 800x600@50Hz scale 1 position 0 0\n"
              "output HEADLESS-2 mode 800x600@50Hz scale 1 position 800 0\n")

    def test_the_x11_screen_follows_a_moved_output(self):
        client = self.wm.open_x11_window("test.x11", "X11", report=True)
        self.assertEqual(self.line(client), b"screen 1600 600\n")
        self.command(self.connect(), "output HEADLESS-2 position 1600 0")
        client = self.wm.open_x11_window("test.x11", "X11", report=True)
        self.assertEqual(self.line(client), b"screen 2400 600\n")


class EnabledOutputTest(x11.X11Helpers):
    """A monitor at 2 enabled left of one at 1: X11's space spreads by 2,
    so the one at 1 moves from 800 to 1600 in it"""
    OUTPUTS = 2
    CONFIG = ("xwayland_scaling disable\n"
              "output HEADLESS-1 mode 800x600@50Hz scale 2 position 0 0\n"
              "output HEADLESS-2 mode 800x600@50Hz scale 1 position 800 0\n")

    def test_the_x11_screen_spreads_as_a_scaled_output_comes(self):
        self.command(self.connect(), "output HEADLESS-1 disable")
        client = self.wm.open_x11_window("test.x11", "X11", report=True)
        self.assertEqual(self.line(client), b"screen 1600 600\n")
        self.command(self.connect(), "output HEADLESS-1 enable")
        client = self.wm.open_x11_window("test.x11", "X11", report=True)
        self.assertEqual(self.line(client), b"screen 2400 600\n")


class CursorHelpers(x11.X11Helpers):
    """Helpers for testing X11 cursor rendering and capture size."""

    def x11cursor_bin(self):
        import os
        build = os.environ.get("BUILD")
        if build:
            return os.path.join(build, "tests", "tidesway", "x11cursor")
        return os.path.join(tidesway.ROOT, "build", "tests", "tidesway", "x11cursor")

    def open_cursor_window(self, size=16, hotspot=4, want_size=(800, 600)):
        import subprocess
        from harness import EVENT_WINDOW
        proc = subprocess.Popen(
            [self.x11cursor_bin(), "window", str(size), str(hotspot)],
            env=self.wm.env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            bufsize=0,
        )
        self.wm.clients.append(proc)
        self.addCleanup(proc.stdout.close)
        self.ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")
        if want_size:
            self.wait_line(proc, f"size {want_size[0]} {want_size[1]}\n".encode())
        return proc

    def wait_line(self, proc, want):
        import select
        from harness import TIMEOUT
        while True:
            self.assertTrue(select.select([proc.stdout], [], [], TIMEOUT)[0], f"never saw {want!r}")
            if proc.stdout.readline() == want:
                return

    def capture_painted(self, output="HEADLESS-1"):
        import subprocess
        from harness import TIMEOUT
        out = subprocess.run(
            [self.x11cursor_bin(), "painted", output],
            env=self.wm.env,
            check=True,
            capture_output=True,
            timeout=TIMEOUT,
        ).stdout.decode().strip()
        return out

    def capture_cursor_session(self, output="HEADLESS-1", want_w=0):
        import subprocess
        from harness import TIMEOUT
        cmd = [self.x11cursor_bin(), "session", output]
        if want_w:
            cmd.append(str(want_w))
        out = subprocess.run(
            cmd,
            env=self.wm.env,
            check=True,
            capture_output=True,
            timeout=TIMEOUT,
        ).stdout.decode().strip()
        return out


class CursorScalingTest(CursorHelpers):
    """An X11 client's cursor renders 1:1 in physical pixels under
    xwayland_scaling disable, updates when the client changes cursors,
    and scales up again once xwayland_scaling is enabled."""
    CONFIG = (NO_BORDER
              + "xwayland_scaling disable\n"
              + "output HEADLESS-1 mode 800x600@50Hz scale 2\n")

    def test_x11_cursor_is_unscaled_and_rescales_on_reload(self):
        from harness import RUN_COMMAND
        proc = self.open_cursor_window(size=16, hotspot=4)
        self.pointer(("move", "100", "100"), ("click",))
        self.wait_line(proc, b"click\n")
        self.windows()
        # At scale 2 with xwayland_scaling disable, the 16x16 X11 cursor
        # draws at 16x16 physical pixels (hotspot 4,4 -> top-left at 196,196).
        self.assertEqual(self.capture_cursor_session(), "16x16 hotspot=4,4")
        self.assertEqual(self.capture_painted(), "16 16 196 196")

        # Changing the cursor live updates via image_surface_commit + frame_done.
        proc.stdin.write(b"cursor 24 6\n")
        proc.stdin.flush()
        self.wait_line(proc, b"cursor 24 6\n")
        self.assertEqual(self.capture_cursor_session(want_w=24), "24x24 hotspot=6,6")
        self.assertEqual(self.capture_painted(), "24 24 194 194")

        # Re-enabling xwayland_scaling scales the same X11 cursor up to 48x48.
        self.wm.write_config(
            NO_BORDER + "xwayland_scaling enable\n"
            + "output HEADLESS-1 mode 800x600@50Hz scale 2\n"
        )
        result, = self.connect().request(RUN_COMMAND, "reload")
        self.assertTrue(result["success"], result)
        self.wait_line(proc, b"size 400 300\n")
        self.windows()
        self.assertEqual(self.capture_cursor_session(), "48x48 hotspot=12,12")
        self.assertEqual(self.capture_painted(), "48 48 188 188")


class FractionalCursorTest(CursorHelpers):
    """At 1.25x fractional scale, a 20x20 X11 cursor stays 20x20 physical
    pixels with xwayland_scaling disable, and scales to 25x25 when enabled."""
    CONFIG = (NO_BORDER
              + "xwayland_scaling disable\n"
              + "output HEADLESS-1 mode 800x600@50Hz scale 1.25\n")

    def test_x11_cursor_is_unscaled_at_fractional_scale(self):
        from harness import RUN_COMMAND
        proc = self.open_cursor_window(size=20, hotspot=5)
        self.pointer(("move", "100", "100"), ("click",))
        self.wait_line(proc, b"click\n")
        self.windows()
        self.assertEqual(self.capture_cursor_session(), "20x20 hotspot=5,5")
        parts = [int(v) for v in self.capture_painted().split()]
        self.assertEqual((parts[0], parts[1]), (20, 20))

        self.wm.write_config(
            NO_BORDER + "xwayland_scaling enable\n"
            + "output HEADLESS-1 mode 800x600@50Hz scale 1.25\n"
        )
        result, = self.connect().request(RUN_COMMAND, "reload")
        self.assertTrue(result["success"], result)
        self.wait_line(proc, b"size 640 480\n")
        self.windows()
        self.assertEqual(self.capture_cursor_session(), "25x25 hotspot=6,6")
        parts_scaled = [int(v) for v in self.capture_painted().split()]
        self.assertEqual((parts_scaled[0], parts_scaled[1]), (25, 25))


class TwoOutputCursorTest(CursorHelpers):
    """Moving an X11 cursor between a scale-1 output and a scale-2 output
    keeps it at 16x16 physical pixels on both."""
    OUTPUTS = 2
    CONFIG = (NO_BORDER
              + "xwayland_scaling disable\n"
              + "output HEADLESS-1 mode 800x600@50Hz scale 1 position 0 0\n"
              + "output HEADLESS-2 mode 800x600@50Hz scale 2 position 800 0\n")

    def test_x11_cursor_stays_unscaled_across_outputs(self):
        self.command(self.connect(), "focus output HEADLESS-1")
        p1 = self.open_cursor_window(size=16, hotspot=4)
        self.command(self.connect(), "focus output HEADLESS-2")
        p2 = self.open_cursor_window(size=16, hotspot=4)

        self.pointer(("move", "100", "100"), ("click",))
        self.wait_line(p1, b"click\n")
        self.windows()
        self.assertEqual(self.capture_cursor_session("HEADLESS-1"), "16x16 hotspot=4,4")
        self.assertEqual(self.capture_painted("HEADLESS-1"), "16 16 96 96")

        self.pointer(("move", "900", "100"), ("click",))
        self.wait_line(p2, b"click\n")
        self.windows()
        self.assertEqual(self.capture_cursor_session("HEADLESS-2"), "16x16 hotspot=4,4")
        self.assertEqual(self.capture_painted("HEADLESS-2"), "16 16 196 196")

        self.pointer(("move", "100", "100"), ("click",))
        self.wait_line(p1, b"click\n")
        self.windows()
        self.assertEqual(self.capture_cursor_session("HEADLESS-1"), "16x16 hotspot=4,4")
        self.assertEqual(self.capture_painted("HEADLESS-1"), "16 16 96 96")


if __name__ == "__main__":
    unittest.main()
