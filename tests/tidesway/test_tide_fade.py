"""Fades on screen, by grim's pixels: with fade_duration, a window fades
in as it opens and the dim fades as focus moves, and without it both are
at once. A fade_duration of an hour keeps a fade near its start for as
long as a test looks, and one of a millisecond is over by then."""

import unittest

import tidesway  # noqa: F401  (sets up harness)
from tidesway import NO_BORDER
from harness import RUN_COMMAND
from test_tide_dimming import BLUE, DIMMED, STRENGTH, DimOnScreenHelpers

BACKGROUND = (0x22, 0x22, 0x22)  # tidewm's rootcolor: no window and no wallpaper
HOUR = "fade_duration 3600000\n"
DIM = f"dim_inactive {STRENGTH}\n"


def nearer(color, a, b):
    """Whether color is nearer a than b."""
    def distance(x, y):
        return sum((i - j) ** 2 for i, j in zip(x, y))
    return distance(color, a) < distance(color, b)


class FadeHelpers(DimOnScreenHelpers):
    """Helpers, with no tests of their own."""

    def middle(self, con_id):
        r = self.windows()[con_id]["rect"]
        return r["x"] + r["width"] // 2, r["y"] + r["height"] // 2

    def reload(self, config):
        self.wm.write_config(config)
        result, = self.connect().request(RUN_COMMAND, "reload")
        return result


class FadeInTest(FadeHelpers):
    CONFIG = HOUR + DIM

    def test_a_window_fades_in_as_it_opens(self):
        window = self.open("test.app")
        self.settle()
        color = self.pixel(*self.middle(window))
        self.assertTrue(nearer(color, BACKGROUND, BLUE), f"{color} already shows")

    def test_a_window_that_was_open_before_fades_stays_shown(self):
        self.assertTrue(self.reload(DIM)["success"])
        window = self.open("test.app")
        self.settle()
        self.assertTrue(self.reload(self.CONFIG)["success"])
        self.assertTrue(self.looks(self.pixel(*self.middle(window)), BLUE))

    def test_the_dim_fades_as_focus_moves(self):
        # Both shown in full first, as their own fades in would hide the dim's
        self.assertTrue(self.reload(DIM)["success"])
        first = self.open("test.first")
        second = self.open("test.second")
        self.command(self.connect(), f"[con_id={first}] focus")
        self.settle()
        self.assertTrue(self.looks(self.pixel(*self.middle(second)), DIMMED))
        self.assertTrue(self.reload(self.CONFIG)["success"])
        # A reload leaves the dim as it was: it doesn't fade in again
        self.assertTrue(self.looks(self.pixel(*self.middle(second)), DIMMED))
        self.command(self.connect(), f"[con_id={second}] focus")
        # The first is fading to dimmed, and the second from it
        self.assertTrue(self.windows()[first]["dimmed"])
        self.assertFalse(self.windows()[second]["dimmed"])
        color = self.pixel(*self.middle(first))
        self.assertTrue(nearer(color, BLUE, DIMMED), f"{color} is dimmed already")
        color = self.pixel(*self.middle(second))
        self.assertTrue(nearer(color, DIMMED, BLUE), f"{color} isn't dimmed any more")
        # Another frame, after wlroots uploads the dim pixel and clears layer->buffer:
        # the fade must still hold, not snap to full dim
        self.settle()
        color = self.pixel(*self.middle(first))
        self.assertTrue(nearer(color, BLUE, DIMMED), f"{color} snapped to dimmed on later frame")

    def test_a_fading_out_dim_layer_shrinks_with_its_window(self):
        self.assertTrue(self.reload(DIM)["success"])
        first = self.open("test.first")
        second = self.open("test.second")
        self.command(self.connect(), f"[con_id={first}] focus")
        self.settle()
        self.assertTrue(self.looks(self.pixel(*self.middle(second)), DIMMED))
        self.assertTrue(self.reload(self.CONFIG)["success"])
        # Focus second: its dim layer starts a long fade-out while first starts a long fade-in.
        self.command(self.connect(), f"[con_id={second}] focus")
        self.command(self.connect(), f"[con_id={second}] floating enable")
        self.command(self.connect(), f"[con_id={second}] resize set 200 px 200 px")
        self.command(self.connect(), f"[con_id={second}] move position 0 px 0 px")
        self.settle()
        r = self.windows()[second]["rect"]
        # Just outside second's shrunken bounds (well within its old tile width):
        # first shows through near BLUE, not covered by a stale dim overlay.
        outside = self.pixel(r["x"] + r["width"] + 100, r["y"] + r["height"] // 2)
        self.assertTrue(nearer(outside, BLUE, DIMMED),
                        f"{outside} outside shrunken window was covered by stale dim layer")



class RoundedFadeTest(FadeHelpers):
    CONFIG = NO_BORDER + HOUR + "corner_radius 12\n"

    def test_a_rounded_windows_corners_rows_fade_in_with_it(self):
        window = self.open("test.app")
        self.settle()
        r = self.windows()[window]["rect"]
        x = r["x"] + r["width"] // 2
        for y in r["y"] + 2, r["y"] + r["height"] // 2, r["y"] + r["height"] - 3:
            color = self.pixel(x, y)
            self.assertTrue(nearer(color, BACKGROUND, BLUE), f"{color} at {x},{y} already shows")

    def test_a_rounded_windows_dim_fades_together_with_its_corners(self):
        # Open both without a fade so their own fades in don't hide the dim's
        rounded_dim = NO_BORDER + DIM + "corner_radius 12\n"
        self.assertTrue(self.reload(rounded_dim)["success"])
        first = self.open("test.first")
        second = self.open("test.second")
        self.settle()
        r = self.windows()[second]["rect"]
        self.assertTrue(self.looks(self.pixel(r["x"] + 1, r["y"] + 1), BACKGROUND),
                        "corner wasn't cut; strips aren't active")
        self.assertTrue(self.reload(HOUR + rounded_dim)["success"])
        # Focus first: second starts fading in to dimmed; draw once so wlroots
        # uploads second's dim pixel and clears layer->buffer
        self.command(self.connect(), f"[con_id={first}] focus")
        self.settle()
        self.pixel(*self.middle(second))
        x = r["x"] + r["width"] // 2
        rows = (r["y"] + 2, r["y"] + r["height"] // 2, r["y"] + r["height"] - 3)
        # On a later frame, top strip, middle and bottom strip all stay near BLUE
        self.settle()
        for y in rows:
            color = self.pixel(x, y)
            self.assertTrue(nearer(color, BLUE, DIMMED), f"{color} at {x},{y} snapped while fading in")
        # Focus second while its dim is near 0: its layer stays enabled to fade out,
        # and the middle must match the top and bottom strips instead of snapping to DIMMED
        self.command(self.connect(), f"[con_id={second}] focus")
        self.settle()
        for y in rows:
            color = self.pixel(x, y)
            self.assertTrue(nearer(color, BLUE, DIMMED), f"{color} at {x},{y} snapped while fading out")


class ShortFadeTest(FadeHelpers):
    CONFIG = "fade_duration 1\n" + DIM

    def test_a_fade_ends_with_the_window_shown_and_the_dim_whole(self):
        first = self.open("test.first")
        second = self.open("test.second")
        self.assertShown({first: True, second: False})
        self.command(self.connect(), f"[con_id={first}] focus")
        self.assertShown({first: False, second: True})


class NoFadeTest(FadeHelpers):
    CONFIG = DIM

    def test_without_fade_duration_a_window_and_its_dim_show_at_once(self):
        first = self.open("test.first")
        second = self.open("test.second")
        self.assertShown({first: True, second: False})


class FadeConfigTest(FadeHelpers):
    CONFIG = ""

    def test_a_bad_fade_duration_fails_the_reload_naming_it(self):
        for line in "fade_duration -1", "fade_duration 3600001", "fade_duration soon", "fade_duration":
            with self.subTest(line=line):
                result = self.reload(line + "\n")
                self.assertFalse(result["success"])
                self.assertIn("fade_duration takes milliseconds from 0 to 3600000", result["error"])


if __name__ == "__main__":
    unittest.main()
