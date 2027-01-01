# Using another computer’s monitors on Hyprland

Build Pontella with Hyprland support on the computer whose desktop you want
to extend or mirror. The computer lending its monitors can keep its usual
build. This option is experimental and off by default.

## Build and check

Install the [Linux build dependencies](building.md) and
[`wlr-protocols`](https://gitlab.freedesktop.org/wlroots/wlr-protocols).
On Arch, install the `wlr-protocols` package. If your distribution does not
package it, see the pinned source and local install in the
[Linux test job](../.github/workflows/tests.yml).

```bash
cmake -S app -B build -G Ninja -DPONTELLA_HYPRLAND=ON
cmake --build build
build/pontella --check
```

Run the check inside your Hyprland session. It checks the compositor socket,
version, Lua support and input permissions without creating a display. The
original implementation targeted Hyprland 0.57.2. If the compositor rejects
`keyword monitor` as unknown, Pontella uses `eval hl.monitor` to configure
virtual displays.

For packages, run one of these commands from `app/installers/`.

```bash
PONTELLA_HYPRLAND=ON ./build-deb.sh
PONTELLA_HYPRLAND=ON BUILDDIR=/tmp/pontella makepkg -s
```

## During a session

**Extend** creates virtual displays to the right of your desktop. **Mirror**
captures an existing display. **Mixed** mirrors one display and adds the
others. Pontella saves the layout in `sitio.json` and restores local
displays it moved when the session ends.

Pontella checks for name conflicts before creating a virtual display. If
`Pontella-1` already exists, even if disabled, Pontella leaves it alone and
reports the conflict. After a crash, inspect `hyprctl monitors all` before
removing a leftover display. A name alone does not establish who created it.

The first picture is sent immediately. With
[wlr-screencopy](https://wayland.app/protocols/wlr-screencopy-unstable-v1) version 2, subsequent requests wait for a screen
change. Version 1 uses ordinary copies. Resuming a stream, changing size
or requesting a keyframe forces a fresh picture even on a still desktop.

Clipboard sharing requires `wlr-data-control`. Selecting text does not share
the primary selection. Pontella skips items that advertise
`x-kde-passwordManagerHint`. Applications may copy sensitive text without
this hint. Turn off clipboard sharing if you do not want copies sent.

## Tests

`bash app/tests/run_all.sh build/tests 3` runs the automated suite offscreen.
It skips the live display test even if its environment variable is set.

Only run this next command in an isolated Hyprland session with `hyprctl`
available. It creates and disables a real virtual display, checks that
Pontella refuses the conflict, removes the test display, then opens a new
one and checks video and cleanup.

```bash
PONTELLA_HYPRLAND_LIVE=1 build/tests hyprlandDisabledOrphan
```
