# Building Pontella

[← Back to the README](../README.md) · Installers: [app/installers/README.md](../app/installers/README.md) · Spanish: [app/LEEME.md](../app/LEEME.md), [app/installers/LEEME.md](../app/installers/LEEME.md)

The application lives in [`app/`](../app). `arch/` and `windows/` hold the original version, which it replaces. All commands below run from `app/`. Code, comments and commit messages are written in English.

- [Requirements](#requirements)
- [Compile](#compile)
- [Packages](#packages)
- [Tests](#tests)
- [Translations](#translations)
- [Code map](#code-map)
- [Good to know](#good-to-know)

## Requirements

| | Linux | Windows |
|---|---|---|
| Compiler | GCC or Clang with C++20 | Visual Studio 2022 with C++ |
| Qt | 6.4 or later | 6.12, `msvc2022_64` |
| OpenSSL | 3 | 3.5 LTS |
| FFmpeg | libavcodec, libavutil, libswscale | shared LGPL build |
| Also | PipeWire, wayland-protocols, CMake, Ninja | CMake, Ninja (both come with Visual Studio) |

On Ubuntu:

```bash
sudo apt install build-essential cmake ninja-build pkg-config qt6-base-dev \
  qt6-base-private-dev libqt6opengl6-dev qt6-wayland libssl-dev libavcodec-dev \
  libswscale-dev libpipewire-0.3-dev libwayland-dev wayland-protocols
```

To let KDE Plasma *use* another computer's monitors you also need Extra CMake Modules, KGuiAddons, plasma-wayland-protocols and, from Plasma 6.8 on, KPipeWire. On Ubuntu 26.04:

```bash
sudo apt install extra-cmake-modules libkf6guiaddons-dev plasma-wayland-protocols
```

## Compile

**Linux**, compiling only:

```bash
cmake -B ~/.cache/pontella -G Ninja && ninja -C ~/.cache/pontella
```

Or compile and install for your user, without a package:

```bash
./install.sh
sudo ./install-system.sh   # once: virtual camera, Wi-Fi, both Ctrl keys, firewall
```

> [!IMPORTANT]
> KWin only lets an *installed* Pontella create displays. Running it straight from the build folder is not enough on KDE.

**Windows**:

```bat
.\build.cmd <Qt> <OpenSSL> <FFmpeg> <output>
.\package.cmd <Qt> <OpenSSL> <FFmpeg> <output> <folder>
```

The second command gathers everything needed to run it into one folder.

## Packages

Run these from `app/installers/`. See [app/installers/README.md](../app/installers/README.md) for details.

| System | Command | Notes |
|---|---|---|
| Windows | `.\build-installer.cmd <Qt> <OpenSSL> <FFmpeg> <compiled> <output>` | After `build.cmd`. Needs Inno Setup 6.3 or later. Not signed |
| Ubuntu | `./build-deb.sh [output]` | Once on each release: the 24.04 package doesn't work on 26.04 |
| Arch Linux | `BUILDDIR=/tmp/pontella makepkg -s` | The virtual camera needs `v4l2loopback-dkms` and your kernel headers |

If you used `install.sh` before, delete `~/.local/bin/pontella` and `~/.local/share/applications/io.github.paell0.Pontella.desktop` first. They hide the packaged ones, and KWin would refuse permission.

## Tests

```bash
QT_QPA_PLATFORM=offscreen ./tests
```

`tests/run_all.sh <program> [how many at once]` runs each test in its own process, which is much quicker. [GitHub does the same](../.github/workflows/tests.yml) on Ubuntu 24.04, Ubuntu 26.04 with KDE and Windows, for every pull request and every change to `main`. It covers everything that works without real screens, devices or a second computer.

By default the tests only use 127.0.0.1 and temporary folders. On Windows, add `-o results.txt,txt` to see the output.

| Variable | Effect |
|---|---|
| `PONTELLA_SCREENSHOTS=folder` | Saves pictures of every window, in both themes, sizes and languages |
| `PONTELLA_SERVE`, `PONTELLA_PEER` | With `tests betweenMachines`, pairs two machines through an SSH tunnel |
| `PONTELLA_NIRI=1 tests niriMirror` | Opens and closes a real niri capture twice and checks for H.264 keyframes. Creates temporary uinput devices without sending input. |
| `PONTELLA_REAL=seconds` | Shares real screens, with the windows out of sight and without grabbing input |
| `PONTELLA_MODE=replicar` or `mixto` | Mirror, or mirror and extend |
| `PONTELLA_MONITORS=1920x1080,1280x1024` | Pretends these are the monitors being lent |
| `PONTELLA_ALL=fake` | Simulated camera, microphone and speakers |

> [!WARNING]
> `PONTELLA_ALL=1` turns on the real camera and microphone and changes your clipboard, which it restores at the end. `PONTELLA_VISIBLE=seconds tests visible` takes over your screens, keyboard and mouse. Use a virtual machine.

## Translations

Source strings are in English. Spanish lives in [`app/i18n/pontella_es.ts`](../app/i18n/pontella_es.ts), which you can edit with Qt Linguist. After changing any text, run `i18n/update.sh` (needs the Qt tools, `qt6-tools` on Arch). The compiled `.qm` file is kept in the repository so that building needs nothing else.

Pontella uses the first language in your system's list that it knows, or English if it knows none. `pontella --lang en` or `--lang es` forces one.

## Code map

| File | What it does |
|---|---|
| `src/identity.*` | Own certificate and paired computers |
| `src/link.*` | One connection: greeting, pairing and session |
| `src/network.*` | Listening, announcements and the current connection |
| `src/channel.*` | A separate connection for each heavy stream |
| `src/session.*` | What is shared while connected |
| `src/capture*` | Lending side: keyboard, mouse and monitor list |
| `src/display.*` | Lending side: decodes with FFmpeg and draws with OpenGL, one thread per monitor |
| `src/target*` | Using side: virtual or mirrored displays, video, keyboard and mouse (`_kwin`, `_gnome`, `_niri`, `_win`) |
| `src/video_linux.*`, `src/video_win.*` | Getting each display's picture and compressing it |
| `src/service_win.*`, `src/virtual_displays_win.*` | `pontella-pantallas`, the Windows service that creates virtual monitors |
| `src/devices*`, `src/audio_win.*` | Sound and camera, both real and virtual |
| `src/camera_dll.cpp` | The Windows 11 virtual camera |
| `src/clipboard.*` | Clipboard text and images |
| `src/files.*` | Copied files and folders: walking, sending in chunks and saving them |
| `src/notify.*` | System notifications |
| `src/bothctrl.c`, `src/wifi.c` | Small Linux helpers: both Ctrl keys and whether the local mouse or keyboard is in use, and Wi-Fi power saving |
| `src/window.*`, `src/desk.*` | Interface and the desk drawing |

## Good to know

- **Firewall.** On Windows, port 47810 is opened on private networks only. On Linux, only if `ufw` is active, and only for the networks connected at install time. For another network, run `sudo /usr/lib/pontella/pontella-sistema poner`.
- **Virtual monitors on Windows** come from [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) and exist only during a session. Mirroring doesn't need them. Uninstalling removes the service but leaves the driver in the Windows driver store, in case another program uses it.
- **Sound on Windows.** While using another computer's monitors, sound plays there and is muted here. The microphone needs VB-CABLE: choose *CABLE Output* in your apps, and don't use VB-CABLE as the Windows output.
- **Wayland.** No program can grab the keyboard from outside, so the windows covering the monitors do it. GNOME asks the first time. If those windows lose focus, for example when the session locks, control returns on its own.

## Versions

The version lives in `app/CMakeLists.txt`, and the packages take it from there. `main` always works; each change is made on its own branch (`feature/…`, `fix/…`) and noted under *Unreleased* in the [changelog](../CHANGELOG.md).

To release: move those notes to the new version, update `app/CMakeLists.txt` and `pkgver` in the `PKGBUILD`, commit, and tag that commit with `git tag -a v0.2.0`. A change that breaks the protocol also raises `Link::Version`.

Then put the four packages in one folder and sign them with `app/installers/sign.sh <folder>`. It writes `actualizar.json`: upload it to the release along with the packages, **with the same file names**. Without it, nobody is told about the new version.

### Update signatures

Pontella looks for `releases/latest/download/actualizar.json`, and for each system it finds the name, size and SHA-256 of the package, and an Ed25519 signature of this text:

```
pontella-actualizacion
<version>
<system: windows, ubuntu24.04, ubuntu26.04 or arch>
<sha256>
```

The public key is in `app/src/signature.h`. The private one is not in the project: it belongs to the maintainer and needs a backup, because losing it means everyone has to install the next version by hand. Pontella only announces a version that is newer than itself and correctly signed for its system. On Linux the package is installed by `pontella-actualizar`, which runs as root through `pkexec` and checks everything again on its own copy.

To try it without the real key, change `PONTELLA_PUBLIC_KEY` and the CMake variable `PONTELLA_RELEASES_URL`, and sign with `PONTELLA_PRIVATE_KEY=<key> PONTELLA_VERSION=<version>`. Copies that were not installed from a package never look for updates.
