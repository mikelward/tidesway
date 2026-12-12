# tidesway

tidesway is [tide]'s fork of sway, as [tidewm] is tide's fork of dwl: sway
1.12 with what tide needs from a compositor, to measure against tidewm
([why][SWAY.md]). It has:

* tide's layouts (`tile`, `threecol`, `twocol`, `monocle`) and tidewm's
  `floating`, with `mfact`, `nmaster`, `single_width`, `zoom` (`zoom next`
  and `zoom prev` for tide's Alt+Tab) and `movestack`, placed before a new
  window is first shown, and tidewm's layout lines and IPC (`man 5 sway`,
  "TIDE'S LAYOUTS");
* tide's focus guard, so a window you didn't ask for never takes focus, with
  tidewm's `grant`, `focus recent` and `focus_guard` lines (`man 5 sway`,
  "TIDE'S FOCUS GUARD");
* tide's dimming: `dim_inactive` darkens every window but the one you're in,
  rather than making it see-through, with tidewm's `dim` command for windows
  that shouldn't dim (`man 5 sway`, "TIDE'S DIMMING");
* tide's fades: with `fade_duration`, a window fades in as it opens and the
  dim fades as focus moves, as tidewm's do (`man 5 sway`, "TIDE'S FADES");
* tide's rounded corners and shadows, as on Hyprland: `corner_radius` rounds
  each window's corners, and `shadows` puts a soft shadow around each
  floating window, the focused window alone or every window, with whichever
  renderer wlroots has (`man 5 sway`, "TIDE'S ROUNDED CORNERS AND SHADOWS");
* a window's shadow as where a drag resizes it, as on Hyprland: a plain left
  press just outside a floating window's edge or corner resizes it, as far
  out as its shadow reaches, or 8 pixels with shadows off; a tile's shadow
  across the edge between the masters and the stack drags that edge. A press
  there doesn't reach the window under it;
* tidewm's background color, `#222222`, where no window or wallpaper is,
  and no swaybg unless an output line gives a background;
* `no_screen_share <namespace>` to black out matching layer-shell surfaces
  (and their popups) in output captures over ext-image-copy-capture;
* tidewm's borders: `default_border` gives every window its border, tiled
  and floating, and a reload changes each one's at once; `client.*` colors
  are checked as tidewm checks them, and an urgent window's color wins over
  the focused one's (`man 5 sway`);
* tide's workspaces, which span every monitor: each output shows its own part
  of the current one, and they all switch together, with tidewm's `persist`
  and `unpersist` commands and its workspace IPC (`man 5 sway`, "TIDE'S
  WORKSPACES");
* tide's focus grabs, over hyprland-focus-grab-v1, for its notification
  center, and on-demand layer surfaces that keep the keyboard until you
  move it (`man 5 sway`, "TIDE'S FOCUS GRABS");
* tidewm's window commands and IPC that tide's shell uses: `minimize`,
  `maximize`, `keep_open`, `send_shortcut`, `unlock` after a locker dies,
  `switch`, named bindings and `rebind`,
  dialogs placed and taken along with their window, floating places
  remembered per app, `position auto` outputs, GET_BINDINGS and the capture
  and output-focus events (`man 5 sway`, `man 7 sway-ipc`);
* tidewm's checks of input lines and `for_window` rules, failing in its
  words (`man 5 sway-input`, `man 5 sway`);
* tidewm's outputs, for nwg-displays and tide's Displays page: output lines
  checked in tidewm's words, never every output off from the config file,
  an output that refuses its settings keeping what it had, the file's
  `power` taken but left, and scaling linear by default (`man 5
  sway-output`);
* tidewm's socket, `tidewm-ipc.UID.PID.sock`, which GET_VERSION calls
  tidewm's, every command run in a list with one that fails, and a tree of
  only outputs, as tidewm's (`man 7 sway-ipc`);
* sharp X11 windows at a fractional scale, with tidewm's `xwayland_scaling
  disable` (`man 5 sway`);
* fixes for what tide hit in sway: a floating window's dialogs stay above it,
  and an X11 window always shows up, past two races in wlroots that could
  leave one unmapped.

It installs a `tidesway` command beside `sway`, started as tidewm is:
`tidesway [-c CONFIG] [-s STARTUP]`. It runs sway on tidewm's look
(`share/tidesway/look.conf`), then CONFIG, tidewm's own
(`~/.config/tidewm/config`) by default, then any `tidesway.d/*.conf` beside
CONFIG, for lines tidewm doesn't know, and runs STARTUP once sway is up.
While CONFIG isn't there or binds no key at its top level, tidewm's
built-in keys work, as its `config.def.h` has them: Alt and a number shows
that workspace, Alt+Shift+Return opens foot, and so on. While CONFIG has
an error, or binds no key that quits, a way to quit (Alt+Shift+q), a
terminal (Alt+Shift+Return) and a launcher (Alt+p) still work under its
own keys, so a broken config never leaves the session with no way to fix
it or leave.
tide's tidesway session starts it. CONFIG's path can't hold a space or a
character a shell reads specially, as sway's `include` can't take one.

How it compares with tidewm, in latency, flicker and tidewm's tests, is in
[MEASUREMENTS.md](MEASUREMENTS.md).

Everything else is sway's, as described below. tidesway builds the same way, with
meson against wlroots 0.20, and releases as `v1.12.0-tide.N`. Report its bugs
here, not to sway.

[tide]: https://github.com/mikelward/tide
[tidewm]: https://github.com/mikelward/tidewm
[SWAY.md]: https://github.com/mikelward/tidewm/blob/main/SWAY.md

# sway

**[English][en]** - [عربي][ar] - [Azərbaycanca][az] - [Česky][cs] - [Deutsch][de] - [Dansk][dk] - [Español][es] - [Français][fr] - [ქართული][ge] - [Ελληνικά][gr] - [हिन्दी][hi] - [Magyar][hu] - [فارسی][ir] - [Italiano][it] - [日本語][ja] - [한국어][ko] - [Nederlands][nl] - [Norsk][no] - [Polski][pl] - [Português][pt] - [Română][ro] - [Русский][ru] - [Српски][sr] - [Svenska][sv] - [Türkçe][tr] - [Українська][uk] - [中文-简体][zh-CN] - [中文-繁體][zh-TW]

sway is an [i3]-compatible [Wayland] compositor. Read the [FAQ]. Join the
[IRC channel] \(#sway on irc.libera.chat).

## Release Signatures

Releases are signed with [E88F5E48] and published [on GitHub][GitHub releases].

## Installation

### From Packages

Sway is available in many distributions. Try installing the "sway" package for
yours.

### Compiling from Source

Check out [this wiki page][Development setup] if you want to build the HEAD of
sway and wlroots for testing or development.

Install dependencies:

* meson \*
* [wlroots]
* wayland
* wayland-protocols \*
* pcre2
* json-c
* pango
* cairo
* gdk-pixbuf2 (optional: additional image formats for system tray)
* [swaybg] (optional: wallpaper)
* [scdoc] (optional: man pages) \*
* git (optional: version info) \*

_\* Compile-time dep_

Run these commands:

    meson setup build/
    ninja -C build/
    sudo ninja -C build/ install

## Configuration

If you already use i3, then copy your i3 config to `~/.config/sway/config` and
it'll work out of the box. Otherwise, copy the sample configuration file to
`~/.config/sway/config`. It is usually located at `/etc/sway/config`.
Run `man 5 sway` for information on the configuration.

## Running

Run `sway` from a TTY or from a display manager.

[en]: https://github.com/swaywm/sway#readme
[ar]: README.ar.md
[az]: README.az.md
[cs]: README.cs.md
[de]: README.de.md
[dk]: README.dk.md
[es]: README.es.md
[fr]: README.fr.md
[ge]: README.ge.md
[gr]: README.gr.md
[hi]: README.hi.md
[hu]: README.hu.md
[ir]: README.ir.md
[it]: README.it.md
[ja]: README.ja.md
[ko]: README.ko.md
[nl]: README.nl.md
[no]: README.no.md
[pl]: README.pl.md
[pt]: README.pt.md
[ro]: README.ro.md
[ru]: README.ru.md
[sr]: README.sr.md
[sv]: README.sv.md
[tr]: README.tr.md
[uk]: README.uk.md
[zh-CN]: README.zh-CN.md
[zh-TW]: README.zh-TW.md
[i3]: https://i3wm.org/
[Wayland]: http://wayland.freedesktop.org/
[FAQ]: https://github.com/swaywm/sway/wiki
[IRC channel]: https://web.libera.chat/gamja/?channels=#sway
[E88F5E48]: https://keys.openpgp.org/search?q=34FF9526CFEF0E97A340E2E40FDE7BE0E88F5E48
[GitHub releases]: https://github.com/swaywm/sway/releases
[Development setup]: https://github.com/swaywm/sway/wiki/Development-Setup
[wlroots]: https://gitlab.freedesktop.org/wlroots/wlroots
[swaybg]: https://github.com/swaywm/swaybg/
[scdoc]: https://git.sr.ht/~sircmpwn/scdoc
