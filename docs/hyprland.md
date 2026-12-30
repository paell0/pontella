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

## How it differs from the GNOME backend

| | GNOME | Hyprland |
|---|---|---|
| Displays | Mutter RemoteDesktop/ScreenCast over D-Bus, virtual connectors | Headless outputs created with `output create headless Pontella-N` over Hyprland IPC, removed with `output remove` |
| Capture | PipeWire stream per display | `zwlr_screencopy_manager_v1` with `wl_shm` XRGB8888, two rotating buffers, `Y_INVERT` handled, cursor overlay included |
| Encoding | `PwVideo`/`FrameEncoder` | `FrameEncoder` on an `EncodeWorker` thread per display, with one pending frame |
| Pointer and keyboard | Mutter RemoteDesktop D-Bus methods | `zwlr_virtual_pointer_v1`, output-bound virtual pointers, and `zwp_virtual_keyboard_v1` on a dedicated Wayland thread and event queue |
| Layout | Temporary `ApplyMonitorsConfig`; local monitors stay where they are when mirroring | Hyprland IPC monitor configuration; virtual displays go right of the local bounding box, saved layout is reused and moved local monitors are restored on normal close, destruction and `lost` |

Both use logind to inhibit sleep while a session is active. Clipboard support
on Hyprland is scheduled for a later phase.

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

Other protocol differences, verified against the generated XML and Hyprland
source:

- `zwlr_virtual_pointer_v1.motion_absolute` has no serial or output argument
  (`time`, `x`, `y`, `x_extent`, `y_extent`). Absolute positioning therefore
  uses one pointer created with `create_virtual_pointer_with_output(seat,
  output)` per display, with clamped local coordinates.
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
restores moved local monitors to their original positions.

If the Pontella process is killed or crashes before `close()`, cleanup does not
run. Hyprland closes the Wayland connection and destroys the virtual keyboard
and pointer objects owned by it, so injected input stops, but the created
`Pontella-N` headless outputs remain registered in Hyprland until removed with
`hyprctl output remove Pontella-N`. Local monitors moved for the arranged
layout stay where they were placed until moved back or Hyprland is
restarted/reconfigured, and the pointer may remain at its last position. Layout
persistence in `sitio.json` is only written on a clean close.
