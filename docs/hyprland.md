# Hyprland backend

Pontella can use another computer's displays on Hyprland through the
`PONTELLA_HYPRLAND` build option. The backend lives in
[`app/src/target_hyprland.cpp`](../app/src/target_hyprland.cpp) and is selected
after KWin and before GNOME in [`app/src/target_linux.cpp`](../app/src/target_linux.cpp).

Build it with `wlr-protocols` installed:

```bash
cmake -S app -B build -G Ninja -DPONTELLA_HYPRLAND=ON
cmake --build build
```

`wlr-protocols` is only required for this option and provides screen copy,
virtual pointer and data control. Virtual keyboard XML is taken from
wayland-protocols when present; otherwise CMake uses
`app/protocols/virtual-keyboard-unstable-v1.xml`.

For the Ubuntu and Debian packages, pass the option through the environment:

```bash
PONTELLA_HYPRLAND=ON ./build-deb.sh [output]
```

The Arch PKGBUILD builds with Hyprland support enabled and lists
`wlr-protocols` as a build dependency.

Packages use `https://github.com/paell0/pontella/releases` as their update
source by default. To build packages whose updater checks another fork's
releases, set `PONTELLA_RELEASES_URL` in the environment; `build-deb.sh` and
the Arch `PKGBUILD` pass it to CMake without changing the default:

```bash
PONTELLA_RELEASES_URL=https://github.com/ikermiranda98/pontella/releases \
PONTELLA_HYPRLAND=ON ./build-deb.sh [output]

PONTELLA_RELEASES_URL=https://github.com/ikermiranda98/pontella/releases \
BUILDDIR=/tmp/pontella makepkg -s
```

The public key stays the upstream key; when the new URL has no signed release,
the updater finds nothing and does not install updates.

## Installing the fork packages

Packages built with
`PONTELLA_RELEASES_URL=https://github.com/ikermiranda98/pontella/releases` use
the fork as their update source instead of upstream, while the default remains
`https://github.com/paell0/pontella/releases`. They keep the existing Pontella
release public key. Download the Windows, Ubuntu or Arch package built with
the fork URL (on the fork's releases page when available) and install it
normally.

> [!WARNING]
> Do not accept an update from upstream Pontella while a build still points
> `PONTELLA_RELEASES_URL` at `paell0/pontella` (for example, a locally built
> package that did not override the default). Upstream releases do not include
> this Hyprland backend, so accepting its signed update would replace the
> Hyprland-capable build. Check that the build uses the fork URL before
> installing updates: the fork has no matching signed release yet, so the
> updater finds nothing instead of switching back to upstream.

## How it differs from the GNOME backend

| | GNOME | Hyprland |
|---|---|---|
| Displays | Mutter RemoteDesktop/ScreenCast over D-Bus, virtual connectors | Headless outputs created with `output create headless Pontella-N` over Hyprland IPC, removed with `output remove` |
| Capture | PipeWire stream per display | `zwlr_screencopy_manager_v1` with `wl_shm` XRGB8888, two rotating buffers, `Y_INVERT` handled, cursor overlay included |
| Encoding | `PwVideo`/`FrameEncoder` | `FrameEncoder` on an `EncodeWorker` thread per display, with one pending frame |
| Pointer and keyboard | Mutter RemoteDesktop D-Bus methods | `zwlr_virtual_pointer_v1`, output-bound virtual pointers, and `zwp_virtual_keyboard_v1` on a dedicated Wayland thread and event queue |
| Clipboard | Mutter RemoteDesktop clipboard over D-Bus | `zwlr_data_control_v1` selection and primary with MIME offers, `x-kde-passwordManagerHint` secret marking, `Clipboard::MaxSize` cap and unfocused reads; falls back to `wl-clipboard` only when the data-control global is missing |
| Layout | Temporary `ApplyMonitorsConfig`; local monitors stay where they are when mirroring | Hyprland IPC monitor configuration; virtual displays go right of the local bounding box, saved layout is reused and moved local monitors are restored on normal close, destruction and `lost`. Mirrored outputs are never created, removed, moved, reconfigured or mode-changed |
| Mirroring | Re-records the PipeWire stream on changes | Captures the existing output through screencopy; a capture failure re-reads `monitors -j`, updates geometry, scale and pointer fence, then retries with a new keyframe instead of failing the session |
| Monitoring | Qt screen signals | Polls `monitors all -j` every 250 ms; manual moves and scale/transform changes update geometry and the pointer fence, and a disabled slot fails only that slot. If the socket drops or a created `Pontella-N` output disappears, it makes one recreation attempt; a failed or repeated loss closes cleanly with one `lost("Hyprland closed the displays")` and no retry loop |
| Sleep inhibition | logind `Inhibit("sleep:idle", ...)` | logind `Inhibit("sleep:idle", ...)` while open; the file descriptor is released in `close()`, rollback and after `lost()` |

## The sacred output prefix

`kOutputPrefix` is defined once in
[`app/src/monitor.h`](../app/src/monitor.h) as `"Pontella-"`. It is sacred
because cleanup depends on it: never reuse the prefix for anything else, and
only ever remove outputs whose name strictly starts with it. On `open()`,
before creating anything, the backend removes only outputs starting with that
prefix that `monitors all -j` still reports (crash leftovers, including
disabled ones; disabled outputs are briefly re-enabled only for removal).
Other outputs with similar names, physical connectors and mirrored outputs are
never touched. Disabling/unavailable slots are tracked separately.

## Clipboard

On Hyprland, Pontella's clipboard uses `zwlr_data_control_manager_v1` for both
the using and lending sides. It covers the `selection` and `primary`
clipboards, MIME offers, unfocused reads, and the
`x-kde-passwordManagerHint=secret` marking so password managers' secrets stay
out of clipboard history. Reads are capped at `Clipboard::MaxSize` (100 MB)
and all requested MIME pipes are drained concurrently. Pontella's own offers
include `application/x-pontella`, which prevents its own selection from
bouncing back.

The backend tests the Wayland global at runtime. It invokes `wl-copy` and
`wl-paste` only when `zwlr_data_control_manager_v1` is absent and the
`wl-clipboard` tools are installed; it never runs them while data control is
available.

## Diagnostics

`pontella --check` reports the Hyprland session and socket, the compositor
version, whether Lua `eval` responds, whether the build has
`PONTELLA_HYPRLAND` and `wlr-protocols`, and whether `/dev/input/event*` is
readable directly or through the setgid `pontella-dosctrl` helper. Every
failure includes a one-line remedy and makes the command exit nonzero. It
does not create displays or change outputs.

## Hyprland 0.57.2 workarounds

These behaviours are specific to Hyprland 0.57.2 and are handled explicitly:

1. **Monitor configuration falls back to Lua `eval`.** `keyword monitor ...`
   is the stable IPC interface, but 0.57.2 answers `unknown request` to it.
   `setHyprMonitor()` tries `keyword` first and only when that response says
   `unknown request` falls back to `eval hl.monitor({...})`. At `open()` a
   trivial `eval return 1` probes whether Lua is available; if keyword is
   rejected and eval is unavailable, `open()` fails with an explicit error
   instead of silently leaving displays unconfigured. A non-`unknown request`
   keyword error is reported as-is.
2. **Keyboard map through a fresh memfd with a trailing NUL.** Hyprland
   rejects the seat keymap file descriptor directly and parses the map as XKB
   text v2. The backend copies the keymap from the seat into a new `memfd`,
   appends a NUL byte, sends length `size + 1` in
   `zwp_virtual_keyboard_v1_keymap`, and closes the descriptor after the
   request. This avoids a map without a terminating NUL or a rejected
   descriptor.
3. **Explicit modifier events from `modifier_map`.** Hyprland 0.57.2 does not
   update XKB modifier state from `zwp_virtual_keyboard_v1_key` alone, so
   Shift+A would arrive lowercase. The backend parses `xkb_keycodes` and
   `modifier_map` from the keymap, tracks held keys and sends
   `zwp_virtual_keyboard_v1_modifiers` with depressed/latched/locked/group.
   Lock and Mod2 toggle on press; other modifiers are depressed while held.
4. **Mirrored capture retried after resolution, scale or transform changes.**
   A Hyprland 0.57.2 screenshare session updates its buffer constraints when
   the output mode, scale or transform changes and rejects an in-flight
   screencopy frame whose buffer no longer matches with `failed`. Instead of
   treating that as a lost display, the backend destroys the failed frame,
   re-reads `monitors all -j` for the new geometry, scale and transform,
   repositions the pointer fence, and retries with a new keyframe. A
   successful frame at a different size also forces a keyframe and refreshes
   the geometry. This applies to both mirrored and created extended outputs.

Logical geometry for scale and transforms follows Hyprland: divide the mode
size by scale first, then swap width and height for odd transforms (1 and 3).
Hyprland 0.57.2 output-bound `motion_absolute` already accepts fractions of the
output's logical rectangle for odd transforms and fractional scales, so the
pointer fence normalizes against the logical rectangle directly without an
inverse transform. Screencopy frames are logically oriented; the frame `flags`
event is read before `ready` and `Y_INVERT` flips rows when present.

Other protocol differences, verified against the generated XML and Hyprland
source:

- `zwlr_virtual_pointer_v1.motion_absolute` has no serial or output argument
  (`time`, `x`, `y`, `x_extent`, `y_extent`). Absolute positioning therefore
  uses one pointer created with `create_virtual_pointer_with_output(seat,
  output)` per display, with clamped local coordinates. `PointerFence` and
  those output-bound absolute moves are only used while `setControl(true)`;
  `setControl(false)` clears the fence and returns the cursor to a local screen
  with an unbound relative move, so a mirrored output's bound pointer does not
  clip it.
- Virtual pointer XML has no `axis_value120`. Wheel steps use `axis`,
  `axis_source(WHEEL)` and `axis_discrete`, followed by `frame()`.
- Virtual keyboard `key` takes the raw evdev code, not `code + 8` (the `+ 8`
  offset belongs to uinput). Qt on the receiving side reports the expected
  native key code when raw evdev is sent.

## Layout and lifecycle

`open()` records the original geometry of any local monitor it moves. On a
handled failure it restores those monitors and removes the outputs it created.
On normal `close()`, destruction and after `lost()`, it saves the arranged
layout in `sitio.json`, removes only the `Pontella-N` outputs it created, and
restores moved local monitors to their original positions. Mirrored outputs
are never created, removed, moved, reconfigured, or mode-changed; their
existing mode and geometry are only read. If a mirrored output changes mode or
resolution, a failed capture or the recovery after it re-reads `monitors -j`
and updates the slot geometry, scale and pointer fence.

If the Pontella process is killed or crashes before `close()`, cleanup does not
run. Hyprland closes the Wayland connection and destroys the virtual keyboard
and pointer objects owned by it, so injected input stops, but the
created `Pontella-N` headless outputs remain registered in Hyprland until the
next `open()` removes those crash leftovers (or until `hyprctl output remove
Pontella-N`). Local monitors moved for the arranged layout stay where they
were placed until moved back or Hyprland is restarted/reconfigured, and the
pointer may remain at its last position. A mirrored output is still left in
its existing mode and position. Layout persistence in `sitio.json` is only
written on a clean close.

If the session loses the Hyprland socket or a created output disappears, the
backend closes the old worker and makes one recreation attempt, reusing each
slot's last recorded geometry/scale/transform and restarting active video
streams with a new keyframe. If that attempt fails, or a retry was already
used, the backend closes cleanly, restores moved local monitors when possible,
removes any of its own outputs when the compositor is still reachable, and
emits exactly one `lost("Hyprland closed the displays")`. There is no retry
loop. Manually moving a `Pontella-N` output re-reads its geometry and updates
the fence/pointer; manually disabling it marks only that slot failed instead
of losing the session, and re-enabling it restarts the slot's video.
