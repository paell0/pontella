# Pontella installers

[← Building](../../docs/building.md) · Spanish: [README.es.md](README.es.md)

| File | What it does |
|---|---|
| `build-installer.cmd`, `pontella.iss` | Windows installer, using Inno Setup 7.0.2 or later |
| `../macos/package.sh` | macOS app and disk image for Apple Silicon |
| `build-deb.sh` | Ubuntu and Debian: `.deb` |
| `PKGBUILD`, `pontella.install` | Arch Linux |
| `stage.sh` | Package files shared across Linux builds |
| `system.sh` | `pontella-system`: permissions, virtual camera and firewall on install and removal (what `../install-system.sh` does manually) |
| `update.c`, `io.github.paell0.pontella.policy` | `pontella-update`: installs a new version as root if properly signed |
| `sign.sh` | Signs a release's packages and creates `update.json` + `actualizar.json` to upload alongside them |
| `camera.c`, `70-pontella-camera.rules` | `pontella-camera`: announces the virtual camera to PipeWire |
| `licenses/` | Licenses for the third-party libraries bundled in the Windows installer |

## Building packages

- **macOS 14+:** `../macos/package.sh [output]` after [setup and build](../../docs/building.md#macos). The DMG includes the self-contained app, a link to Applications and bilingual instructions. Replace it manually to update.
- **Windows:** `.\build-installer.cmd <Qt> <OpenSSL> <FFmpeg> <compiled> <output>`, after `..\build.cmd`. The installer is not signed, so SmartScreen will warn.
- `.\build-portable.ps1 <build> <output>\package <output>` Build the Windows portable ZIP from the compiled app and the clean installer staging folder. Use a fresh output directory.
- **Ubuntu:** `./build-deb.sh [output]`, once per release (the 24.04 package does not work on 26.04). Needs the build dependencies listed in `../../docs/building.md`. On 26.04, for Plasma *using* support, also install `extra-cmake-modules libkf6guiaddons-dev plasma-wayland-protocols libxkbcommon-dev`. Install with `sudo apt install ./pontella_*.deb`.
- **Arch Linux:** `BUILDDIR=/tmp/pontella makepkg -s`, then `sudo pacman -U pontella-*.pkg.tar.zst`. The virtual camera is optional: install `v4l2loopback-dkms` and your kernel headers.

If you previously installed with `../install.sh`, delete `~/.local/bin/pontella` and `~/.local/share/applications/io.github.paell0.Pontella.desktop` first: they shadow the packaged files, and KWin would refuse permission. If you installed when the app was called Puente, remove `~/.local/bin/puente` and `org.puente.Puente.desktop`, and pair your computers again.

When publishing a release, also update the download links in `README.md` and `docs/readme/README.es.md`: they contain the version number.

## Good to know

- **Firewall.** Windows: port 47810 on private networks only; if the network is marked public, it will not connect. Linux: configured only if `ufw` is active, and only for networks connected at install time; on another network, run `sudo /usr/lib/pontella/pontella-system poner`. With another firewall, open port 47810 (TCP and UDP) manually.
- **Virtual camera.** Announcing it requires writing to a kernel sysfs file owned by root. The package grants access to the `video` group, and `pontella-camera` runs with that group. It takes no arguments, only touches Pontella's camera, and only obeys the active local user at the seat. Nobody needs to be added to any group.
- **Uninstalling.** On Windows, the uninstaller asks whether to delete the identity and paired computers. On Linux, they stay in `~/.config/pontella`.
- **Virtual displays on Windows:** provided by [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) 26.12.3 (MIT, signed by SignPath), stored verbatim in `driver/`: changing even one byte invalidates its signature. The `PontellaPantallas` service creates the monitors when connecting and removes them on disconnect. Uninstalling removes the service; the driver remains idle in the Windows driver store in case another program uses it.
