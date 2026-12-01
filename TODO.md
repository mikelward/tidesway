# TODO

tidesway is a prototype: sway 1.12 with what tide needs from a compositor, to measure
against tidewm (tidewm's `SWAY.md` and its `experiments/sway/REPORT.md`). Items go in
this order, one PR each; each makes more of tidewm's suite pass.

## Plan

- ~~**Layouts**~~. Done: tide's `tile`, `threecol`, `twocol` and `monocle`, with
  `mfact`, `nmaster`, `single_width`, `zoom` and `movestack`, tidewm's layout
  lines and its `layout` IPC (`sway/tide/`).
- ~~**Focus guard**~~. Done: tidewm's grants, held windows and status popups,
  a canceled grant's placement, `grant`, `grant extend`, `grant --or-recent`,
  `focus recent` and `focus_guard`, with GET_SEATS' `last_input` and a
  window's `workspace` and `output` (`sway/tide/focus.c`).
- ~~**Dimming**~~. Done: tidewm's `dim_inactive` and `dim`, a black layer
  over every window but the focused one, which clicks go through, with a
  window's `dim` and `dimmed` in IPC (`sway/tide/dim.c`).
- ~~**Workspaces spanning every monitor**~~. Done: each workspace a group of
  sway's per-output workspaces of one name, its parts, on every output and
  switching together, with `persist` and `unpersist`, tidewm's workspace IPC
  and events, one ext-workspace group, and a disabled output's windows
  joining the parts left (`sway/tide/workspace.c`).
- ~~**Measure**~~. Done: tidewm's suite and the experiment's benchmarks, against
  tidewm, in `MEASUREMENTS.md`: tidewm's latency, no intermediate states and no
  wrong frames on close; 348 of 665 of the suite (`measure.yml`, `bench/`).
- ~~**Fail on regressions**~~. Done: the `test` job fails when a test in
  `tests/tidewm-harness/passing.txt` stops passing, unless `flaky.txt` lists it
  (`tests/tidewm-harness/gate`).
- ~~**Rounded corners and shadows**~~. Done: tide's look on Hyprland, its
  `rounding` and `shadow`. `corner_radius` rounds each window's corners, and
  `shadows`, `shadow_blur_radius` and `shadow_color` put a soft shadow around
  each floating one, the focused one or them all, on wlroots' own scene graph
  and any of its renderers
  (`sway/tide/look.c`; *Decisions needing review* says how, and why not
  SceneFX). Still Hyprland's alone: blur and animations.
- **A tide session**. tide's shell runs on tidesway as on tidewm, from tide's
  own config and conf's over it, so the Appearance page's rounded corners
  reach it (maintainer, 2026-11-14). In order:
  - ~~tidewm's `bindsym --desc`, a later `bindsym --name` line redefining the
    name, and a minimized pinned window staying open~~. Done: tide's
    `tidewm/tide.conf` and conf's `config/tidewm/config` over it load but for
    one line.
  - ~~`fade_duration`, that line: a window fades in as it opens, and the dim
    fades as focus moves, as tidewm's and Hyprland's do~~. Done
    (`sway/tide/fade.c`): tide's config and conf's over it load whole.
  - ~~A `tidesway` command, started as tidewm is, with `-c` and `-s`~~.
    Done (`tide/tidesway.in`, which the harness's `run` now is): tidewm's
    look, the config, then `tidesway.d/*.conf` beside it, where tide can
    put `corner_radius`, which tidewm would fail on.
  - ~~Then, in tide: its tidesway session (mikelward/tide#495) runs that
    command; the Appearance page writes `corner_radius` to
    `tidesway.d/`; and `tide-setup` builds tidesway.~~ Done.
- ~~**The color behind windows**~~. Done: tidewm's `rootcolor`, `#222222`,
  where no window or wallpaper is, rather than black unless swaybg runs
  (`sway/tide/background.c`), so `test_effects`' tests of a shadow on it
  and of a window that opens dimmed fading in pass, and so do its two in
  tidewm's floating layout, now that tidesway has it.
- ~~**Track sway**~~. Done (`.github/workflows/track-sway.yml`,
  `.github/track-sway`): a weekly check of `swaywm/sway` opens a deduplicated
  issue when a newer release tag appears (a deliberate rebase updating
  `version` and `RELEASE_BASE`) or when unpicked commits land on the current
  release branch (`v1.12`) for cherry-picking. Why this can't sync as tidewm
  does: tide's `docs/dwl-vs-sway.md`.
- ~~**X11 at a fractional scale**~~. Done: tidewm's `xwayland_scaling disable`
  (tide's SPEC §17, Hyprland's `xwayland:force_zero_scaling`), as tidewm's `x11.h`
  does it: a zxdg_output_manager_v1 only Xwayland sees, giving each output's box
  spread by the largest scale; X11 configures and input points translated to and
  from those boxes; and the scene showing an X11 buffer one pixel to one. All of
  tidewm's `test_xwayland` passes (2026-11-16): the two that assume tidewm's
  1px border now that `look.conf` has it, and the drag out of a window now
  that the pointer stays on it as its button comes up (*Decisions needing
  review*).
- ~~**Input lines in tidewm's words**~~. Done: the input command failing when no
  device matches, an unknown `type:`, `xkb_switch_layout` past the keymap's
  layouts, and XKB's errors as "XKB can't make a keymap of its xkb_ settings".
  Still sway's: a keymap that fails only once a later line merges into it is
  blamed on that later line, not on the line that set its layout as tidewm's is.
- ~~**Outputs and IPC as tidewm's**~~. Done, for nwg-displays, which tide's
  Displays page runs: output lines checked in tidewm's words, the file never
  leaving every output off, an output refusing its settings keeping what it
  had, the file's `power` taken but left, a command's power after its other
  settings, a head a display tool didn't move left beside the others, and
  linear scaling; tidewm's socket name and GET_VERSION, an answer to any
  message type, a command list running past a failure, and a tree of outputs
  alone (`sway/tide/outputapply.c`, `outputcheck.c`, `ipc.c`).
- **Session management**: `xdg-session-management-v1`, as tidewm's *Plan*
  has it, with the same state under `~/.local/state` and the draft's
  `xx_session_manager_v1` name for Chromium. Status (2026-12): staging in
  `wayland-protocols` 1.48+; KWin 6.7.5+ implements it natively; Hyprland
  has none; wlroots has no helper yet (MR 5321 open; use wlroots' own if
  merged by then); Chromium speaks only `xx_session_manager_v1` behind
  `--enable-features=WaylandSessionManagement` (off by default) and most
  other apps don't speak it yet, so `ReopenedData.qml` stays as fallback.
  Handle the same edge cases as tidewm (`ReopenedData.qml`/`askForName`
  coordination, `in_use`, atomic writes + TTL pruning, recreated workspaces,
  changed outputs, focus guard, and opaque per-app session isolation).

## Baseline

`tests/tidewm-harness/passing.txt` is the baseline CI holds tidesway to: the 341
tests that pass on main (2026-11-09, `9612edaf`, tidewm main at `1f47ac2`), less
the 9 then in `flaky.txt`, and since then `GrantTest`'s grant on a workspace, once
its crash was fixed, and each test a later PR made pass. A PR that makes a test pass for good adds it there. CI runs
tidewm's suite at the commit `ci.yml`'s `TIDEWM_REF` pins, so tidewm's changes
reach it only through a PR that moves the pin and updates the lists. The pin
moved from `1f47ac2` to `e6e7c3f` on 2026-11-13: Debian testing took wtype 0.5,
which numbers the keys it types from 2, and two of `test_inputs`' tests of a
keyboard in its own group pressed a key by its number; `e6e7c3f` is the first
commit whose tests press it as either wtype numbers it. Of the tests its 15
commits added, the eight that pass went into `passing.txt`. A ninth,
`test_capture`'s capture of a window on a workspace not shown, passed in 5
runs of 6 and failed once with "failed buffer-constraints", so it was left
out. The cause (2026-11-14): sway tells a new window no size at first, so
the app drew at its own, mapped, and was then told its place's; the new
event went at map, and a capture begun then had a buffer for the old size.
A window's new event now waits for the size (`sway/tide/announce.c`), and
that test and its neighbor passed 56 runs of 56, so it's in. It moved again, to tidewm's main at `96a691b`, on
2026-11-14, with tidewm's `--desc`, its redefining of a named binding and its
keeping a minimized pinned window open, which tide's and conf's configs need
(below). Of that suite's 765 tests, 640 are in `passing.txt`: those that passed
in three runs. Two of `test_borders`' passed in only some, so they're out;
one, a fullscreen window's border, was in and passed only when the tree was
read before the window's first frame. GET_TREE now says a fullscreen window
has none, so it and the other pass each time, and with the fades (below) two
of `test_effects`' do: 643. `FadeTest`'s dim fading as focus moves passed in
one run of two, so it's out. It moved again, to tidewm's main at `1f28603`, on
2026-11-14, with tidewm's `shadows disable|floating|active|all` and its
`shadow` in GET_TREE: of its 800 tests, 674 are in `passing.txt`, 30 of them
its new shadow tests. Its other 5 new ones can't pass: four read the color
behind windows and one is in its floating layout (above). It moved again, to
tidewm's main at `6a2a706`, on 2026-11-15, with tidewm's named bindings with no
key (`bindsym --name NAME none`), which tidesway now takes too, and its
minimize focusing the window under the pointer: of its 826 tests, 693 are in
`passing.txt`. 18 are its new ones: twelve of `test_borders`' colors, three of
named bindings with no key, and three minimizes that leave focus with the
window you were in before. `FadeTest`'s dim fading as focus moves passed in
eight runs of eight, so it's in too. Six of the new `test_borders` ones fail
each time, where sway's colors and errors aren't tidewm's: a failed reload's,
a translucent border's, urgent over focused, `client.focused_inactive`'s
default and two errors' words. Its test of a minimize focusing the window
under the pointer passes now that tidesway's does: 694. Its test of a floating window reaching
onto another output passes now that a floating window moved by pixels keeps
its output, as tidewm's keeps its monitor (2026-11-15). Then (2026-11-15) tidesway
took tidewm's border colors, its `default_border` and the color behind windows,
and three single failures: 23 more pass, in `test_borders`, `test_effects`,
`test_fullscreen`, `test_resize` and `test_vt`. Two of `test_borders`' can't
pass while `look.conf` says `default_border none`, as they start from tidewm's
1px border (*Decisions needing review*), and two of `test_effects`' are in
tidewm's floating layout. With tidewm's config file in GET_CONFIG,
its built-in keys and rules, its mode blocks and binding checks, and a
release binding being a tap (2026-11-15), 34 more pass, 27 of them
`test_config`'s, in four runs of four: 750. Three of `test_config`'s still
fail: two read `tidewm:` in the log, where tidesway says `tidesway:`
(*Decisions needing review*), and the escaped space at a line's end, which
tidesway keeps (its own `test_tide_config.py`), is in an `exec` whose `;`
sway still splits. Then 18
more, each passing in seven runs: tidewm's quoted workspace names and
grants, its button-binding and rule-match errors, a floating window moved
by direction, the pointer starting in the middle, an enabled output's kept
layouts, a switch with no output, and a keyboard's layout when the
environment's fails: 768. With them, two more that waited on GET_CONFIG
or tidewm's log, in five runs: `test_rules`' rule errors, and
`test_config`'s environment keymap, as the XKB environment's message says
`tidewm:` (*A layout XKB hasn't got in the environment*): 770. tidewm's
`exec` taking the rest of its line, which passes that escaped space, its
floating layout, which passes `test_effects`' two there, and its other
command fixes make 22 more pass, each in three runs: 792.
tidewm's outputs and IPC (2026-11-15) make 23 more pass, in three runs
each: 815. One of `test_ipc`'s still fails, the unsupported message, which
asks for GET_MARKS (*sway's GET_MARKS stays*). It moved again, to tidewm's
main at `2942f4f`, on 2026-11-15, with tidewm's test of a grant you moved on
from waiting for its key, and a skipped block's inner blocks no longer
closing its mode: of its 828 tests, 818 are in `passing.txt`. The grant
test, now `MovedOnNotificationTest`'s, passes each time, so it's out of
`flaky.txt`, and the new mode-block test passes, each in four runs. It moved again, to
tidewm's main at `7064216`, on 2026-11-15, with tidewm's shadow as the drag
zone, which tidesway takes in the same change: of its 856 tests, 846 are in
`passing.txt`. 29 are new, each passing in three runs: all 28 of
`test_shadow_drag`, and `test_effects`' click through a tile's shadow away
from the edge, which takes the place of the one on the edge. With tidewm's
1px border in `look.conf` (2026-11-16), four more pass: `test_borders`' two
and `test_xwayland`'s two that start from it; and with the pointer kept on
a window as its button comes up, `test_xwayland`'s drag out of one.

Before any tide patch, tidewm's suite on sway 1.12 as forked (2026-11-08, tidewm main
at `1f47ac2`): **117 of 664 pass**, 421 fail, 126 error, 0 time out. A test with
subtests counts once per subtest. Nothing passes yet in layouts, split, minimize,
maximize, layers, floating, dimming, capture, seats or urgency; focus passes 5 of 95.
Each patch's PR says how far it moves this.

## Decisions needing review

- **Rounded corners without SceneFX** (2026-11-13): SwayFX rounds corners
  with SceneFX, which replaces wlroots' scene graph and renderer. SceneFX
  0.5 builds against wlroots 0.20 and Debian testing packages it, but it
  draws with GLES2 alone: not pixman, which tidewm's suite runs on (it needs
  a GPU or `/dev/udmabuf`), and not Vulkan, which sway's HDR needs. sway's
  window capture also walks wlroots' own scene graph, not SceneFX's. So
  tidesway keeps wlroots' and draws the corners itself: a rounded window's
  surfaces are clipped to the rows between its corners, and the rows the
  corners are in, a strip of `corner_radius` rows at its top and its bottom,
  are composited by wlroots' renderer into a buffer of their own, with the
  corners cut out, smoothed in the output's pixels. A strip is drawn again
  when a commit damages its rows, a subsurface commits, or the window's size
  or dimming changes: two small render passes each. Not measured against
  `MEASUREMENTS.md` yet. The pointer in a strip goes to the surface under
  it. Any change to a subsurface of a rounded window asks for a frame, and a
  surface wholly in them, which the scene graph has clipped out and never
  tells of a frame, is told by the strip's output's (#18's review).
- **Which windows stay square** (2026-11-13): a fullscreen one, as on
  Hyprland; one with a border or title bar of sway's, which tide's look has
  none of and which would stay square around it; a floating one that draws
  its own corners and shadow past its geometry, as GTK's do; an X11 one in
  its output's own pixels on a scaled output (`xwayland_scaling disable`),
  whose surface isn't in the layout's units; one with a color description
  (HDR), as the strips are composited as sRGB; and one narrower than two
  radii or no taller.
- **Corners during a resize** (2026-11-13): while sway shows a window's
  saved buffers, waiting for its client to draw at a new size, its strips
  stay as they were, with those buffers, and both change in the same frame.
- **Which windows cast a shadow** (2026-11-14): `shadows
  disable|floating|active|all`, tidewm's names, for tide's setting; `enable`
  still means `floating`, which was all there was. A window that draws its
  own shadow gets none, nor does a fullscreen or maximized one. The falloff
  is Hyprland's `render_power 2`, gone at `shadow_blur_radius`, tide's
  `range`.
- **A tile's shadow** (2026-11-14): tiles touch, so one's falls on its
  neighbors, and sway stacks tiles in the order it lays them out. So a
  tile's shadow isn't in its window's tree, as a floating window's is, but
  in one of two trees beside sway's tiles, below the floating windows, as
  tidewm has them: the focused tile's over every tile, and with `all` the
  others' under them all, where only gaps show them. Hyprland draws the
  focused tile last to the same end. With no gaps, `all` and `active` look
  the same but for floating windows. `active` goes by the window GET_TREE
  calls focused: the floating container it's in, if it's in one; the tab
  showing, with its tabs. A tile's shadow is cut off at its output's window
  area, or a lone tile's would fall on the bar and the next output. It
  takes its window's opacity and fade, not being in its tree.
  GET_TREE's `shadow`, tidewm's, goes by the config and the commands so
  far, not by what's laid out yet, so it's right as a command returns.
- **The look's lines** (2026-11-13): `shadows` is tidewm's
  (its main, `d6171f7`); `corner_radius`, `shadow_blur_radius` and
  `shadow_color` are SwayFX's, as tidewm has none. Config file only, as
  `dim_inactive` is. Off unless the config has
  them, as sway looks.
- **Release tags** (2026-11-08): `v<sway version>-tide.N`, sway's version padded to
  three parts, N the commits since `RELEASE_BASE` (sway's release commit, in
  `meson.build`): `v1.12.0-tide.1` is the first. sway tags `1.12` and `1.12.1`, with
  no `v` and no `-tide`, so they can't collide, and the tag says which sway it's
  built on. In semver it's a pre-release, sorting below `1.12.0`; `v1.12.N` would
  sort right, but `v1.12.1` would be ours and `1.12.1` sway's.
- **A new workspace's layout** (2026-11-08): tide's, as in tidewm: `tile`, or
  `threecol` on an ultrawide output, or `default_layout`'s. A workspace in sway's
  layouts is reached only by one of sway's layout or split commands.
- **sway's layouts on a tide workspace** (2026-11-08): `layout splith|splitv|
  stacking|tabbed|default`, `layout toggle split|all|...` and `split*` put the
  workspace back in sway's layouts, then do what they do in sway, rather than
  failing; a `layout` naming one of tide's puts it back in tide's. `mfact`,
  `nmaster`, `single_width` and `movestack` fail on a workspace in sway's
  layouts, as tidewm's fail in its floating layout.
- **A shadow as the drag zone** (2026-11-15): as tide's Hyprland config has
  it since tide#521 (tide's SPEC §6, "Resizing by an edge"). A plain left
  press just outside a floating window resizes it by that edge or corner:
  as far out as a shadow reaches (`shadow_blur_radius`), or 8 pixels where
  the config gives no window one. Stock sway resizes a floating window by
  its border alone, so with tide's `default_border none` it had no edge to
  drag. The zone takes the press from what's under it. A tile's shadow
  across the master/stack edge widens `resize_grab`'s zone: the focused
  tile's with `shadows active`, on its neighbor's side and only beside it,
  and both sides with `shadows all`. The pointer shows a resize cursor
  over either zone, which the tiles' edge didn't have. Focus doesn't
  follow the pointer into a zone, as in tidewm: else, with `shadows
  active`, the shadow, and the zone, would go as the pointer reached it.
  Floating windows' zones stack as the scene does, across outputs.
  Guesses: a tile in the floating layout has no zone, as it isn't a
  floating window; a touch or a pen's tap in a zone still goes to the
  window under it; with a shadow color that can't be seen the zone is the
  8 pixels.
- **tidewm's floating layout** (2026-11-15): `layout floating` places no
  tile: each stays where it was, taking its place back after fullscreen or
  maximize, and `layout toggle` with no layout before goes there, as in
  tidewm. A new tile there opens in the middle at its own size, at most
  4/5 of the window area, where tidewm's opens at the monitor's corner. A
  tile there casts a shadow as a floating window does, over the tiles, but
  only `shadows all` and `active` give it one, as in tidewm. Still sway's: floating windows stay above
  every tile, where tidewm stacks them all by focus; among the tiles, the
  focused one is on top. A drag with `floating_modifier` moves a tile as a
  tile, where tidewm floats it.
- **A flat tree in a tide layout** (2026-11-08): a workspace in a tide layout
  keeps its windows direct children of the workspace. Setting a tide layout
  drops sway's split containers (and makes a tabbed or stacked workspace a
  row); a new window, or one moved in or tiled again, goes in unwrapped, even
  with `workspace_layout tabbed|stacking`; sway's split commands go back to
  sway's layouts. `focus` and `move` by direction go by tidewm's rule for
  a tile, so they don't nest either; anything else that nests is laid out in
  tree order, and `zoom`, `movestack` and the next new window flatten it.
- **Status popups float** (2026-11-08): a window with neither an app ID nor a
  title floats, guard or no guard, as in tidewm, so `zoom` and the tiles
  never meet it; `focus next|prev` and the arrow keys pass it by while the
  guard holds it.
- **A grant's workspace and `assign`** (2026-11-08): an `assign` rule's
  workspace wins over a grant's `--workspace`, as it does over a canceled
  grant's place. In tidewm a grant's `--workspace` wins over the rules; here
  both places are chosen where sway chooses a new window's workspace.
- **`focus next` with nothing focused** (2026-11-08): goes to the workspace's
  most recent window, or one the guard holds, in sway's layouts as in tide's,
  where sway's did nothing; otherwise a held window in sway's layouts could
  be reached only by the pointer.
- **Unbalanced quotes** (2026-11-08): sway strips a lone `"` before a
  command sees it. `grant`, `workspace`, `persist` and `unpersist` read
  their quotes as tidewm does (2026-11-15): `grant "app` fails with
  "expected app ids", and a name in double quotes is a name, `next` or
  `back_and_forth` too, and one with no closing quote, or more after it,
  fails. `workspace number NAME` with a NAME that isn't a number names it,
  where sway failed.
- **Commands as tidewm splits them** (2026-11-15): a command ends at a `;`
  or `,` outside double quotes, an apostrophe being no quote, and an `exec`
  takes the rest of the list, `;` and all, as written, as tidewm's do, so
  tide's `next_attention` binding, a shell `{ ...; }`, runs whole. sway
  ended `exec` at the first `;` and let `'` quote one. An `exec` whose rest
  is one quoted word still loses the quotes, as sway's did and tidewm's
  wouldn't; a `}` closes a config block only as a line's first word, as in
  tidewm, where sway took one at a line's end.
- **Activations with the guard off** (2026-11-08): `focus_on_window_activation`
  decides, as in sway, unless a grant names the app. tidewm marks every
  ungranted activation urgent, guard or no guard; here that holds with the
  guard on, whatever the setting says.
- **The focused window stays undimmed under a launcher** (2026-11-09): a
  window dims unless it's the one GET_TREE calls focused, tidewm's rule. In
  sway that window keeps the name while a layer surface, such as tide's
  launcher, has the keyboard, so it stays undimmed, where tidewm dims every
  window then.
- **The dim covers a window's content, not sway's borders or title bars**
  (2026-11-09): tidewm's layer covers its borders too. tide has neither, and
  sway's colors already mark the focused one's.
- **What an output shows** (2026-11-09): every window on its workspace, a
  hidden tab of a tabbed or stacked container included, as tidewm counts a
  monocle's hidden windows; a fullscreen one, on the workspace or across
  every output, counts alone.
- **A click on a window not yet drawn at its place** (2026-11-09): goes to
  that window, as GET_TREE places it. sway shows a window's new place only
  once its client has drawn it there, or after 200 ms, so a click right
  after a window opens or moves found nothing; a press now shows every
  window's new place at once, as that timeout would, and the part of a
  place its client hasn't drawn yet still takes the pointer. tidewm
  places windows at once, with no wait.
- **A part on every output** (2026-11-09): every workspace has a part on every
  output, empty or not, so `GET_TREE` lists every workspace under each
  output, as tidewm's does, and a workspace goes only when every part is
  empty. Parts made only on demand would leave the tree closer to sway's.
- **No workspace moves to an output** (2026-11-09): `move workspace to
  output` fails, ext-workspace's assign does nothing, and `workspace NAME
  output OUTPUT` lines move no part, as a workspace is on every output
  already. tidewm has none of these.
- **A disabled output's windows** (2026-11-09): go to the part of their
  workspace on the first output left, as new windows go there, tiled or
  floating, each with a `move` window event. sway would move its whole
  workspaces over. Its parts' layouts wait for it, by its name, as tidewm
  keeps a disabled monitor's (2026-11-15).
- **A floating window's own resize during a configure** (2026-11-10, deferred
  from #13's review): a floating window takes a size its client chose only
  once the client has answered every configure, so a tile's size arriving
  late isn't taken. A client that resizes itself while an unrelated
  configure, such as an activation's, is unanswered, then commits the same
  size again, keeps its old box until its next change of size. Taking the
  size once the configures drain instead let a tile's late size in (3 of 60
  runs of `test_fullscreen.GuardTest`'s held-request test). A fix needs to
  tell a client's own size from a stale one sway sent.
- **A reload with an error fails** (2026-11-10): `reload` fails, naming its
  first three errors as "FILE:LINE: ERROR", an included file's included, then
  how many more, and keeps the config it had, as tidewm's does; sway's always
  succeeded, showing errors in swaynag, and skipped an included file's. A
  missing included file is still skipped.
- **Config errors in tidewm's words, sway's lines kept** (2026-11-10): an
  unknown line, a binding's unknown key or flag, and bad `bindsym`,
  `bindswitch`, `set` and `include` lines say what tidewm's do. sway's own
  flags and lines stay, but for those tidewm's tests call errors
  (2026-11-15): `bindsym --border`, for a click on a border tide's look has
  none of, `bindswitch --reload`, `bindswitch` in a mode, and `bindcode
  --whole-window` and `--name`. A `bindcode` key is a number from 8 up,
  where sway took any word as keycode 0. `Lock` in a binding is ignored, as
  tidewm's `CLEANMASK` ignores Caps Lock; sway already matched a letter's
  binding with Caps Lock on. A mode in the file is a block, as
  in tidewm (2026-11-15): `mode NAME` alone there, which started sway in that
  mode, is an error, as are `mode --pango_markup NAME {` and a block in a
  mode, and their lines go with them to their own `}`. A block inside one
  goes too, to its own `}`, where tidewm stops at the first `}`, which can
  close the mode around them and make the mode's later lines the top
  level's.
- **GET_CONFIG shows tidewm's file** (2026-11-15): the config the `tidesway`
  command writes includes tidewm's file by a `tidewm_config` line, tidesway's
  own, so GET_CONFIG's `config`, `path` and `included_configs`, and
  GET_VERSION's `loaded_config_file_name`, are that file's, as tidewm's are,
  not the written config's. A file `-c` names that isn't there is an error at
  startup, said as tidewm says it, `tidewm:` and all, as tidesway's other
  messages in tidewm's words are. sway run on a config of its own shows that
  config, as before.
- **tidewm's built-in keys** (2026-11-15): while tidewm's file is missing or
  binds no key at its top level, the keys of tidewm's `config.def.h` work
  there, as tidewm's tests expect (`sway/tide/keys.c`), each as the IPC
  command tidewm's own would run, but for Alt+f, tidewm's floating layout,
  which tidesway hasn't, and Ctrl+Alt+F1 to F12, which change VT in sway
  anyway. Only under the `tidesway` command: sway's own config binds what it
  binds. They're keys tidewm users know, but a tidesway build has no
  `config.h` to change them in, and the messages still call them
  `config.h`'s, as tidewm's docs do. While there's no file, its two example
  rules apply too, as a `for_window` and an `assign` line: an app ID with
  `Gimp_EXAMPLE` in it floats, and one with `firefox_EXAMPLE` opens on
  workspace 9.
- **Workspaces are named by number** (2026-11-10): a new workspace takes the
  next free number, so tidesway starts on `1`, as tidewm does. sway named it
  after the first workspace a binding shows.
- **Binding events and command replies as i3's** (2026-11-10): a binding
  event has one `input_code` and one `symbol`, without sway's `input_codes`
  and `symbols` lists, and a failed command's reply gives `parse_error` only
  when it's true, as i3 and tidewm do. A client reading sway's lists gets
  none.
- **Outputs named as tidewm names them** (2026-11-10): by Hyprland's
  description too; GET_OUTPUTS gives a missing make, model or serial as ""
  where sway said "Unknown"; in the file, a line naming what an output is
  beats one naming its connector whatever the order; and the output command
  fails for a name no output has, where sway kept it for one that might
  connect later.
- **Focus on close goes under the pointer** (2026-11-10): closing the window
  you're in focuses the window under the pointer, by the windows' places
  once they've moved in, with the focus guard on or off, as tidewm and
  tide's SPEC §14.2 have it; sway focused the one you were in before.
- **Named bindings** (2026-11-10): `bindsym --name` and `rebind`, as tidewm's.
  A rebind binds each key as a `bindsym` line with the name's flags would,
  taking the key from the binding that had it, without swaynag's warning.
- **Known flaky: maximize ended by focus** (2026-11-10):
  `test_maximize.MaximizeTest.test_another_window_on_the_workspace_taking_focus_ends_it`
  fails 2 runs in 60 under load: the test client prints "maximized" but
  not "unmaximized", though WAYLAND_DEBUG shows sway sending the configure
  without the maximized state each time. Not found yet; it's in
  `flaky.txt`.
- **for_window in tidewm's words** (2026-11-15): a `for_window` line is
  checked as tidewm checks one, failing in its words, but with sway's
  criteria's names, their valueless `all`, `floating` and `tiling`, and
  spaces around `=`, which tidewm's rejects and sway's configs may have. A
  match PCRE2 can't finish is logged as tidewm logs it, "tidewm: for_window
  rule N: couldn't match its KEY: WHY", as tidewm's tests look for that
  prefix; the rule runs nothing, as before.
- **A button's binding needs --whole-window** (2026-11-15): `bindsym
  Mod4+button2` without it fails, as tidewm's does: sway would bind it over
  title bars and borders, which tide's look has none of. A button's binding takes no `--release`,
  as tidewm's takes none, and a key that isn't a button says so.
- **A layout XKB hasn't got in the environment** (2026-11-15): once XKB
  can't make a keymap of the environment's `XKB_DEFAULT_*` names, the log
  says which, as tidewm's does ("tidewm: XKB can't make a keymap of the
  environment's ..."), and every keymap leaves them out from then on, so a
  keyboard gets XKB's own layout, us, where sway's had no keymap at all.
- **A floating window moved by direction** (2026-11-15): `move left` and
  the rest with no distance send a floating window straight to the next
  output that way, at the same place in its window area, as tidewm's do,
  where sway moved it 10 px. Moved by pixels it keeps its output, as
  tidewm's keeps its monitor, where sway gave it to the output its middle
  was on. A distance that isn't one is a parse error.
- **The pointer starts in the middle** (2026-11-15): of the leftmost
  output, the top one of those level with it, as tidewm's does, where
  sway's started near the first output's corner; GET_SEATS says where it
  is, as tidewm's `pointer`.
- **floating_modifier resizes by the corner** (2026-11-10): the modifier and
  the resize button resize a floating window by its bottom right corner,
  which the pointer jumps to, as tidewm's and dwl's do, where sway resized
  by the corner nearest the pointer. The harness's config has
  `floating_modifier Mod1`, as tidewm's built-in mouse does.
- **No events before a window's new one** (2026-11-10): a window's `new`
  event now comes once its `for_window` rules have run and it has its place,
  as tidewm sends it, and the events its rules would cause before then
  (`floating`, `move`, `title`) aren't sent: `new` says what they did. sway
  sent `new` first, then the rules' events.
- **tidewm's floating places** (2026-11-10): a window floating as it opens
  takes tidewm's place (its parent's middle, or the window area's, capped at
  80% of the output), where sway centered it on the workspace at its own
  size, with `floating_maximum_size`. A floating window's client-chosen size
  waits, too, while sway has a configure scheduled but not yet sent.
- **No `urgent allow|deny`** (2026-11-10): `urgent` takes only `enable` and
  `disable`, as tidewm's does, and every window may mark itself. Each mark,
  by an activation, the guard, X11's hint coming on or `urgent enable`, is
  the most recent, with tidewm's `urgent_order`, even on a window already
  marked. sway's `allow` and `deny` fail.
- **A binding's event when its command fails** (2026-11-10): a binding sends
  its binding event whether or not its command succeeds, as tidewm's does,
  where sway sent it only on success; a key bound to `kill` in a window kept
  open says it ran. Criteria that match nothing fail with tidewm's "No
  window matches the criteria", where sway said "No matching node."
- **A window keeps its id as it maps again** (2026-11-10): sway gave the new
  container a new id; tidesway gives it the window's first, as tidewm does,
  so a shell that knows it by id still does.
- **On-demand layer surfaces wait for a click** (2026-11-10): one that takes
  the keyboard on demand, such as a notification's reply field, gets it when
  clicked, as tide's SPEC §14.1 has it, where sway gave it the keyboard as it
  opened in the top or overlay layer and as the pointer crossed it. Once it
  has it, only focus you move (a click, a binding, a command), an exclusive
  layer surface or the lock takes it, as with a focus grab.
- **A virtual keyboard or pointer going leaves the seat one** (2026-11-10): the
  seat keeps its keyboard, or pointer, when the last to go was virtual, as
  wtype's is once it has typed, so clients keep theirs, as tidewm's seat
  does. A real one going still takes it, so a client can tell none is
  plugged in; tide's lock and greeter go by udev (`tide keyboards`) anyway.
- **Focus doesn't follow a jump** (2026-11-10): a pointer motion with no
  time, as a virtual pointer's, moves the pointer without
  `focus_follows_mouse` focusing what it lands on, as in tidewm, and the
  next motion over a window focuses it. tidewm's tests jump the pointer so;
  in sway the jump focused a held window under it
  (`test_focus.HeldCloseTest`, tidesway#7) and the output under it, so a
  drag there started on the wrong output (`test_split.TwoMonitorsTest`).
  Both were flaky. It changes sway's behavior for tools such as `wlrctl`
  that send no time.
- **Flaky tests** (2026-11-09): a test that passes and fails on the same code goes
  in `tests/tidewm-harness/flaky.txt` with a reason, and never fails CI, rather
  than being retried. The 9 put there each flipped in 12 CI runs of main's code
  (main's re-runs and the last commits of the workspaces and measure branches):
  five X11 first-map timeouts, `FollowTest`'s dialog stacking, `HeldCloseTest`
  (above, tidesway#7), and two seen once each with no known cause (`GrantTest`'s
  closed IPC connection, `TwoMonitorsTest`'s resize). `GrantTest`'s was a crash,
  since fixed, and it's back in `passing.txt`. By 2026-11-10 each had its cause
  fixed and moved to `passing.txt`, leaving `flaky.txt` empty: the X11 ones
  were two races in wlroots (`sway/tide/xwayland.c`).
- **`passing.txt` by hand** (2026-11-09): nothing rewrites it. The PR that makes a
  test pass adds it, from the "Newly passing" list in the `test` job's summary,
  so each addition is reviewed. tidewm is pinned (`TIDEWM_REF` in `ci.yml`), so
  a test it renames or removes fails the gate as missing only in the PR that
  moves the pin, which updates the list.
- **Input lines checked as tidewm checks them** (2026-11-10): an on or off input
  setting such as `tap` takes only what sway's `parse_boolean` reads, so `tap
  maybe`, which sway took as off, fails. An input line in the config file with a
  quote it doesn't close fails. The `input` command over IPC fails when no device
  matches, as tidewm's does, where sway kept it for a device that came later; the
  config file's lines still wait for one.
- **X11 windows open within their size hints** (2026-11-10): an X11 window
  opens at the size its hints allow, as in tidewm, where sway opened a window
  that asks for a minimum bigger than it is at its own size.
- **The pointer stays on a window as its button comes up** (2026-11-16):
  sway moved the pointer to the window under it as the last button came up;
  tidesway, as tidewm, leaves it on the window pressed until it next moves.
  Xwayland handles its input later, so a press, a drag onto another window
  and a release in one burst lost the press; tidewm's
  `test_a_drag_out_of_an_x11_window_stays_in_its_pixels` passes now. What
  the pointer was last over is what's under it, so its next move focuses
  nothing new by itself, as before.
- **Only floating X11 windows keep their pixels** (2026-11-10): with
  `xwayland_scaling disable`, a floating X11 window keeps its pixel size on an
  output of another scale. Windows in a floating split are laid out within it as
  tiles are, so like tiled ones they take the layout's size there, as in tidewm,
  which has no floating splits; a split may hold Wayland windows too, whose
  pixels follow the output's scale.
- **tidewm's 1px border** (2026-11-16): `look.conf` now says tidewm's own
  default, `default_border pixel 1`, not `none`; tide's `tidewm/tide.conf`
  says none itself, so tide's session is as it was. A config without the
  line gets tidewm's border, so `test_borders`' two and `test_xwayland`'s
  two that start from it pass. A floating window's size as it opens, the
  80% cap and picture-in-picture's quarter, counts its border in, as
  tidewm's does. tidesway's own tests that look at pixels say
  `default_border none`, as tidewm's own do (the maintainer asked for the
  differences fixed).
- **No window draws its own decorations in place of a border** (2026-11-15):
  sway gave a floating window that draws its own decorations no border
  (`csd`), and told an xdg-decoration client floating it could draw its own.
  tidesway does as tidewm does: every window has `default_border`'s border,
  and xdg-decoration is server-side, floating or not. A GTK dialog keeps its
  own title bar inside the border; with tide's `default_border none` nothing
  changes but GET_TREE saying `none` rather than `csd`.
- **A command list runs on past a failure** (2026-11-15): sway stopped a
  `RUN_COMMAND` at the first command it didn't know or couldn't parse;
  tidesway runs the rest and gives each its result, as tidewm does.
- **tidesway calls itself tidewm over IPC** (2026-11-15): tide's shell and
  `tide-msg` speak to tidewm, and tidesway answers as it, so they work
  unchanged: its socket is tidewm's, `tidewm-ipc.UID.PID.sock`, and a dead
  one's is removed as tidewm's is; GET_VERSION's `variant` is `tidewm`, its
  `human_readable` is `tidewm VERSION (tidesway)`, and a `tidesway` field of
  its own gives its version. tide still needs to know which it is where
  versions differ: `tide-msg --if-current` compares the running tidewm's
  version with the installed `tidewm -v`'s, so on tidesway it finds them
  different and leaves the reload unsent; it should compare `tidesway` with
  `tidesway -v`'s (a tide change).
- **sway's GET_MARKS stays** (2026-11-15): tidewm answers a message type it
  hasn't, GET_MARKS among them, with `{"success": false}`. tidesway has
  sway's marks, so it answers GET_MARKS as sway does, and only a type
  neither has fails, as tidewm's does, where sway sent nothing. So tidewm's
  `test_an_unsupported_message_fails_politely`, which asks for GET_MARKS,
  can't pass.
- **The scratchpad in the tree only while it's used** (2026-11-15): tidewm's
  tree is the root and its outputs; sway's has the `__i3` output for the
  scratchpad too. tidesway leaves it out while the scratchpad is empty, as
  tide never uses it, so a client walking the tree finds only outputs; a
  window moved there brings it back.
- **Linear scaling by default** (2026-11-15): sway's default `scale_filter`
  is `smart`, nearest at an integer scale; tidesway's is `linear`, as
  tidewm always scales, so GET_OUTPUTS says what nwg-displays reads from
  tidewm. Windows drawn at a lower scale than their output's look softer at
  an integer scale than on sway; `scale_filter smart` or `nearest` brings
  sway's back.
- **Outputs keep what they had** (2026-11-15): an output that refuses its
  settings keeps its mode, scale and turn, as tidewm's does, where sway
  searched for others it might take, which could leave it off. Each output
  is tried alone first, so on hardware where outputs share a limit (bandwidth)
  and fail only together, sway's search still decides.
- **`tidewm:` in the log where tidewm's tests read it** (2026-11-15): an
  output that's on though its line disables it, or refuses its settings, is
  said in the log as tidewm says it, `tidewm: ...`, as the XKB environment's
  message is, so tidewm's tests that read it pass. The config's own startup
  errors say `tidesway:` (*GET_CONFIG shows tidewm's file*), so two of
  `test_config`'s can't pass. One word for them all is the maintainer's call;
  either is a one-word change at each `sway_log`.
