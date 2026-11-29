"""A dialog goes along when its window moves to another workspace: if it
had focus and that workspace isn't shown, focus moves on, so the hidden
dialog hears no keys; a fullscreen one stays so, and comes back from it
in the middle of its window. A floating window maximized while
fullscreen gets its floating place back, not the output's."""

import unittest

import tidesway  # noqa: F401  (sets up harness)
from harness import EVENT_WINDOW, TidewmTest


class DialogFollowFocusTest(TidewmTest):
    def test_a_focused_dialog_that_goes_away_with_its_window_has_focus_no_more(self):
        ipc = self.connect()
        ipc.subscribe("window")
        client = self.wm.open_window("test.app", "test.app", stdin=True)
        parent = ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")["container"]["id"]
        client.stdin.write(b"dialog\n")
        client.stdin.flush()
        dialog = ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new"
                                and e["container"]["app_id"] == "test.app.dialog")["container"]["id"]
        self.command(self.connect(), f"[con_id={dialog}] focus")
        self.command(self.connect(), f"[con_id={parent}] move container to workspace other")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "move"
                       and e["container"]["id"] == dialog)
        self.assertFalse(self.windows()[dialog]["focused"])


class FullscreenDialogFollowTest(TidewmTest):
    """A fullscreen dialog that goes along with its window stays fullscreen
    as it was, and comes back from it in the middle of its window."""

    def setUp(self):
        super().setUp()
        self.ipc = self.connect()
        self.ipc.subscribe("window")

    def open_with_dialog(self):
        client = self.wm.open_window("test.app", "test.app", stdin=True)
        parent = self.ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")["container"]["id"]
        client.stdin.write(b"dialog\n")
        client.stdin.flush()
        dialog = self.ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new"
                                     and e["container"]["app_id"] == "test.app.dialog")
        return parent, dialog["container"]["id"]

    def move(self, parent, dialog, workspace):
        self.command(self.connect(), f"[con_id={parent}] move container to workspace {workspace}")
        self.ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "move"
                            and e["container"]["id"] == dialog)

    def test_it_comes_back_in_the_middle_of_its_window_where_that_went(self):
        # On two, the window goes in the stack, off the middle of the output
        self.command(self.connect(), "workspace two")
        self.wm.open_window("test.other", "test.other")
        self.ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")
        self.command(self.connect(), "workspace 1")
        parent, dialog = self.open_with_dialog()
        self.command(self.connect(), f"[con_id={dialog}] fullscreen enable")
        self.move(parent, dialog, "two")
        self.command(self.connect(), f"[con_id={dialog}] fullscreen disable")
        windows = self.windows()
        p, d = windows[parent]["rect"], windows[dialog]["rect"]
        self.assertAlmostEqual(d["x"] + d["width"] / 2, p["x"] + p["width"] / 2, delta=1)
        self.assertAlmostEqual(d["y"] + d["height"] / 2, p["y"] + p["height"] / 2, delta=1)

    def test_a_global_one_is_still_the_one_another_fullscreen_window_ends(self):
        parent, dialog = self.open_with_dialog()
        self.wm.open_window("test.other", "test.other")
        other = self.ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new"
                                    and e["container"]["app_id"] == "test.other")["container"]["id"]
        self.command(self.connect(), f"[con_id={dialog}] fullscreen enable global")
        self.move(parent, dialog, "two")
        self.assertEqual(self.windows()[dialog]["fullscreen_mode"], 2)
        self.command(self.connect(), f"[con_id={other}] fullscreen enable")
        windows = self.windows()
        self.assertEqual((windows[dialog]["fullscreen_mode"], windows[other]["fullscreen_mode"]),
                         (0, 1))


class MaximizedWhileFullscreenTest(TidewmTest):
    def test_its_floating_place_comes_back(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.wm.open_window("test.app", "test.app")
        con = ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")["container"]["id"]
        self.command(self.connect(), f"[con_id={con}] floating enable")
        before = self.windows()[con]["rect"]
        for command in ["fullscreen enable", "maximize enable", "fullscreen disable",
                        "maximize disable"]:
            self.command(self.connect(), f"[con_id={con}] {command}")
        self.assertEqual(self.windows()[con]["rect"], before)



class RulePlacedTest(TidewmTest):
    CONFIG = ('for_window [app_id="^test.placed$"] floating enable, '
              "resize set 300 200, move position 10 20\n")

    def test_a_rules_size_and_place_stay(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.wm.open_window("test.placed", "test.placed")
        con = ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")["container"]["id"]
        rect = self.windows()[con]["rect"]
        self.assertEqual((rect["x"], rect["y"], rect["width"], rect["height"]),
                         (10, 20, 300, 200))

if __name__ == "__main__":
    unittest.main()
