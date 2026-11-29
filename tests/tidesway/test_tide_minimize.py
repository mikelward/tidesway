"""Minimizing the window you're in takes the keyboard from it, even when
it's alone on its workspace, which then has focus: sway took the
workspace as focused already and left the hidden window hearing keys."""

import select
import unittest

import tidesway  # noqa: F401  (sets up harness)
from harness import EVENT_WINDOW, GET_OUTPUTS, GET_TREE, TIMEOUT, TidewmTest


class MinimizeKeyboardTest(TidewmTest):
    def line(self, client):
        self.assertTrue(select.select([client.stdout], [], [], TIMEOUT)[0], "it said nothing")
        return client.stdout.readline()

    def test_a_lone_window_minimized_hears_no_keys(self):
        ipc = self.connect()
        ipc.subscribe("window")
        client = self.wm.open_window("test.typist", "test.typist", stdout=True, keys=True)
        self.addCleanup(client.stdout.close)
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")
        # The headless seat has a keyboard once a virtual one comes
        self.press("-k", "Escape")
        while self.line(client) != b"typing\n":
            pass
        self.press("-k", "a")
        while self.line(client) != b"key a\n":
            pass
        self.command(self.connect(), "minimize")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        self.press("-k", "b")
        # Brought back, the next key it hears is the one after
        self.command(self.connect(), "[app_id=test.typist] focus")
        self.press("-k", "c")
        line = self.line(client)
        while line and not line.startswith(b"key "):
            line = self.line(client)
        self.assertEqual(line, b"key c\n", "the minimized window heard a key")



class MinimizedSplitTest(TidewmTest):
    """In sway's own layouts, a split whose windows are all minimized
    takes no room, so the window beside it fills the output."""

    def test_a_split_of_minimized_windows_takes_no_room(self):
        ipc = self.connect()
        ipc.subscribe("window")

        def opened(app_id):
            self.wm.open_window(app_id, app_id)
            return ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new"
                                  and e["container"]["app_id"] == app_id)["container"]["id"]

        self.command(self.connect(), "layout splith")
        first = opened("test.first")
        self.command(self.connect(), "splitv")
        second = opened("test.second")
        right = opened("test.right")
        self.command(self.connect(), f"[con_id={right}] move right")
        output, = self.connect().request(GET_OUTPUTS)
        for con in (first, second):
            self.command(self.connect(), f"[con_id={con}] minimize")
            ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        self.assertEqual(self.windows()[right]["rect"]["width"], output["rect"]["width"])


class MinimizedRemapTest(TidewmTest):
    """A minimized window that unmaps and maps again is a new window,
    shown, not one still minimized, though it doesn't take focus."""
    CONFIG = 'no_focus [app_id="^test.remap$"]\n'

    def line(self, client):
        self.assertTrue(select.select([client.stdout], [], [], TIMEOUT)[0], "it said nothing")
        return client.stdout.readline()

    def test_a_minimized_window_mapped_again_is_shown(self):
        ipc = self.connect()
        ipc.subscribe("window")
        client = self.wm.open_window("test.remap", "test.remap", stdin=True, stdout=True)
        self.addCleanup(client.stdout.close)
        con = ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")["container"]["id"]
        self.wm.open_window("test.other", "test.other")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new"
                       and e["container"]["app_id"] == "test.other")
        self.command(self.connect(), f"[con_id={con}] minimize")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        # It has heard what minimizing told it before it unmaps, as a real
        # app would have; a configure crossing the unmap is its own error
        client.stdin.write(b"ping\n")
        client.stdin.flush()
        while self.line(client) != b"pong\n":
            pass
        client.stdin.write(b"remap\n")
        client.stdin.flush()
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new"
                       and e["container"]["id"] == con)
        self.assertTrue(self.windows()[con]["visible"])


class HeldMinimizeTest(TidewmTest):
    """Minimizing the window you're in hands focus to no window the focus
    guard holds, as tidewm's doesn't: one left alone on the workspace waits
    for you there, and the workspace has focus."""
    CONFIG = "focus_guard enable\n"

    def test_a_held_window_left_alone_waits_when_the_focused_one_is_minimized(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.command(self.connect(), "grant test.one")
        _, one = self.open_window(ipc, "test.one")
        _, held = self.open_window(ipc, "test.held")
        self.command(self.connect(), f"[con_id={one['id']}] minimize enable")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        windows = self.windows()
        self.assertEqual(((windows[held["id"]]["focused"], windows[held["id"]]["urgent"]),
                          [i for i, w in windows.items() if w["focused"]]),
                         ((False, True), []))


class RuleMinimizedTest(TidewmTest):
    CONFIG = 'for_window [app_id="^test.hidden$"] minimize enable\n'

    def test_a_rule_that_minimizes_a_window_keeps_it_so(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.wm.open_window("test.hidden", "test.hidden")
        con = ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "new")["container"]["id"]
        self.assertFalse(self.windows()[con]["visible"])

class ZoomSkipsMinimizedTest(TidewmTest):
    """zoom skips minimized windows in the tiling list rather than
    unminimizing them when promoting the next visible window to master."""

    def test_zoom_skips_minimized_windows(self):
        ipc = self.connect()
        ipc.subscribe("window")
        _, a = self.open_window(ipc, "test.a")
        _, b = self.open_window(ipc, "test.b")
        _, c = self.open_window(ipc, "test.c")
        self.command(self.connect(), f"[con_id={b['id']}] minimize enable")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        self.command(self.connect(), f"[con_id={a['id']}] focus")
        self.command(self.connect(), "zoom")
        windows = self.windows()
        self.assertFalse(windows[b["id"]]["visible"], "minimized window stays minimized")
        self.assertTrue(windows[c["id"]]["focused"], "next visible window becomes master and focused")


class RestoreFloatingSplitChildTest(TidewmTest):
    """Restoring a minimized child of a floating split container keeps it
    in its floating container instead of moving it into tiling."""

    def test_restoring_floating_split_child_keeps_it_floating(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.command(self.connect(), "layout splith")
        _, a = self.open_window(ipc, "test.a")
        self.command(self.connect(), "splitv")
        _, b = self.open_window(ipc, "test.b")
        self.command(self.connect(), f"[con_id={a['id']}] focus")
        self.command(self.connect(), "focus parent")
        self.command(self.connect(), "floating enable")
        self.command(self.connect(), f"[con_id={a['id']}] minimize enable")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        self.command(self.connect(), f"[con_id={a['id']}] minimize disable")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        tree = self.connect().request(GET_TREE)

        def ids_under(nodes):
            found = set()
            for n in nodes:
                found.add(n["id"])
                found.update(ids_under(n.get("nodes", [])))
                found.update(ids_under(n.get("floating_nodes", [])))
            return found

        def find_ws(node):
            if node.get("type") == "workspace":
                if a["id"] in ids_under([node]):
                    return node
            for child in node.get("nodes", []) + node.get("floating_nodes", []):
                hit = find_ws(child)
                if hit:
                    return hit
            return None

        ws = find_ws(tree)
        self.assertIsNotNone(ws)
        self.assertIn(a["id"], ids_under(ws.get("floating_nodes", [])), "restored child stays floating")
        self.assertNotIn(a["id"], ids_under(ws.get("nodes", [])), "restored child is not moved to tiling")
        self.assertIn(b["id"], ids_under(ws.get("floating_nodes", [])))


class MinimizedFullscreenTest(TidewmTest):
    """fullscreen enable on a minimized window keeps the state for when it
    comes back, as tidewm's does, rather than cover its workspace unseen."""

    def test_it_goes_fullscreen_when_it_comes_back(self):
        ipc = self.connect()
        ipc.subscribe("window")
        _, a = self.open_window(ipc, "test.a")
        _, b = self.open_window(ipc, "test.b")
        self.command(self.connect(), f"[con_id={b['id']}] minimize enable")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        self.command(self.connect(), f"[con_id={b['id']}] fullscreen enable")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "fullscreen_mode")
        # a, which it doesn't cover, is still shown
        windows = self.windows()
        self.assertEqual((windows[a["id"]]["visible"], windows[b["id"]]["visible"],
                          windows[b["id"]]["fullscreen_mode"]), (True, False, 1))
        # toggle sees the state it keeps
        self.command(self.connect(), f"[con_id={b['id']}] fullscreen toggle")
        self.assertEqual(self.windows()[b["id"]]["fullscreen_mode"], 0)
        self.command(self.connect(), f"[con_id={b['id']}] fullscreen toggle")
        self.command(self.connect(), f"[con_id={b['id']}] minimize disable")
        width = self.connect().request(GET_OUTPUTS)[0]["rect"]["width"]
        windows = self.windows()
        self.assertEqual((windows[b["id"]]["visible"], windows[b["id"]]["fullscreen_mode"],
                          windows[b["id"]]["rect"]["width"]), (True, 1, width))


class HeldMinimizedFullscreenTest(TidewmTest):
    """fullscreen disable on a minimized window the focus guard holds ends
    the fullscreen it asked for while held: focusing it later doesn't
    make it fullscreen after all."""
    CONFIG = "focus_guard enable\n"

    def test_a_disable_while_minimized_ends_a_held_request(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.command(self.connect(), "grant test.one")
        self.open_window(ipc, "test.one")
        _, held = self.open_window(ipc, "test.held")
        self.assertFalse(self.windows()[held["id"]]["focused"], "it isn't held")
        for command in ("fullscreen enable", "minimize enable", "fullscreen disable", "focus"):
            self.command(self.connect(), f"[con_id={held['id']}] {command}")
        window = self.windows()[held["id"]]
        self.assertEqual((window["focused"], window["minimized"], window["fullscreen_mode"]),
                         (True, False, 0))

    def test_a_held_request_is_the_state_it_comes_back_to(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.command(self.connect(), "grant test.one")
        self.open_window(ipc, "test.one")
        _, held = self.open_window(ipc, "test.held")
        for command in ("fullscreen enable", "minimize enable"):
            self.command(self.connect(), f"[con_id={held['id']}] {command}")
        # Minimized, it says it's fullscreen to come back, as one not held does
        self.assertEqual(self.windows()[held["id"]]["fullscreen_mode"], 1)
        self.command(self.connect(), f"[con_id={held['id']}] focus")
        window = self.windows()[held["id"]]
        self.assertEqual((window["focused"], window["fullscreen_mode"]), (True, 1))


class MinimizedLookTest(TidewmTest):
    """A minimized window isn't shown: it isn't dimmed nor casts a shadow,
    and doesn't count as a second window that makes the one shown dim."""
    OUTPUTS = 2
    CONFIG = "dim_inactive 0.5\nshadows all\nshadow_color #ffffffff\nshadow_blur_radius 8\n"

    def test_it_neither_dims_nor_casts_a_shadow_nor_dims_the_one_shown(self):
        ipc = self.connect()
        ipc.subscribe("window")
        _, a = self.open_window(ipc, "test.a")
        _, b = self.open_window(ipc, "test.b")
        self.command(self.connect(), f"[con_id={b['id']}] minimize enable")
        ipc.next_event(EVENT_WINDOW, lambda e: e["change"] == "minimize")
        # Focus on the other output, so a is shown alone and unfocused
        here = self.windows()[a["id"]]["output"]
        there, = [o["name"] for o in self.connect().request(GET_OUTPUTS) if o["name"] != here]
        self.command(self.connect(), f"focus output {there}")
        windows = self.windows()
        self.assertEqual((windows[a["id"]]["dimmed"], windows[b["id"]]["dimmed"]),
                         (False, False))
        self.assertEqual((windows[a["id"]]["shadow"], windows[b["id"]]["shadow"]),
                         (True, False))


class RuleMinimizedGrantTest(TidewmTest):
    """A window a rule minimizes as it opens stays so though a grant gives
    it focus: on the grant's workspace, or behind a fullscreen window."""
    CONFIG = 'for_window [app_id="^test.hidden$"] minimize enable\n'

    def test_a_grant_with_a_workspace_doesnt_bring_it_back(self):
        ipc = self.connect()
        ipc.subscribe("window")
        self.command(self.connect(), "grant --workspace two test.hidden")
        _, hidden = self.open_window(ipc, "test.hidden")
        window = self.windows()[hidden["id"]]
        self.assertEqual((window["visible"], window["minimized"]), (False, True))

    def test_a_grant_behind_a_fullscreen_window_doesnt_bring_it_back(self):
        ipc = self.connect()
        ipc.subscribe("window")
        _, video = self.open_window(ipc, "test.video")
        self.command(self.connect(), f"[con_id={video['id']}] fullscreen enable")
        self.command(self.connect(), "grant test.hidden")
        _, hidden = self.open_window(ipc, "test.hidden")
        windows = self.windows()
        self.assertEqual((windows[hidden["id"]]["minimized"],
                          windows[video["id"]]["fullscreen_mode"]), (True, 1))


if __name__ == "__main__":
    unittest.main()
