# Hyprland (experimental)

Install Pontella on the Hyprland computer to use another computer's monitors, keyboard and mouse. You can mirror an existing screen, extend your desktop with virtual monitors or combine both. The Arch Linux and Ubuntu 26.04 packages include this backend from 0.4.0. Ubuntu 24.04 lacks the required Wayland and KDE development libraries. Source builds keep this option off by default.

Follow the [Linux build instructions](building.md). Also install libxkbcommon, KGuiAddons 6, Extra CMake Modules and wayland-protocols with the staging image capture source, image copy capture and foreign toplevel list XML files. On Arch the additional packages are `libxkbcommon kguiaddons extra-cmake-modules wayland-protocols`.

```sh
cmake -S app -B build -G Ninja -DPONTELLA_HYPRLAND=ON
cmake --build build
```

Run the Qt Wayland client inside Hyprland 0.57.2 or newer with `hyprctl` on PATH. The session must expose virtual keyboard, virtual pointer and image copy capture with shared memory buffers. Background clipboard sync requires Wayland data control. Only connect to a trusted peer.

Pontella creates temporary headless outputs via hyprctl and applies runtime monitor rules. It does not write your Hyprland configuration. On disconnect it checks each temporary output's name, ID and backend before removing it. Reconnect after changing the local monitor layout. If Pontella crashes, check `hyprctl monitors` for leftover Pontella outputs.

## Integration tests

Use a disposable Hyprland session with its own Wayland socket, seat, clipboard, home directory and D-Bus session. Install wl-clipboard. These tests create outputs, send input and replace clipboard contents. Never run them on your working desktop.

```sh
export PONTELLA_TEST_ISOLATED_HYPRLAND=1
build/test-hyprland
build/tests hyprlandLoopback
```

The loopback test pairs two local peers over TLS and checks decoded landscape and portrait video. CI builds the backend in an Arch container and runs the offscreen suite. It also boots a disposable KVM guest with a virtual GPU, read-only userspace and loopback networking only. Hyprland runs inside a private virtual KWin session. Missing compositor support, skipped live tests and timeouts fail the job.

To reproduce on a disposable Linux host with Docker and KVM, run this from the repository root.

```sh
docker run --rm --device /dev/kvm --shm-size=512m -v "$PWD:/src:ro" archlinux:base bash /src/.github/ci/hypr-container.sh
```
