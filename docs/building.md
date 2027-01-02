# Building Pontella

[← Back to the README](../README.md) · Installers: [app/installers/README.md](../app/installers/README.md) · Spanish: [app/README.es.md](../app/README.es.md), [app/installers/README.es.md](../app/installers/README.es.md)

The application lives in [`app/`](../app). `arch/` and `windows/` hold the original version, which it replaces. All commands below run from `app/`. Code, comments and commit messages are written in English.

- [Requirements](#requirements)
- [Compile](#compile)
- [macOS](#macos)
- [Android viewer](#android-viewer)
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

For [experimental Hyprland support](hyprland.md), add `-DPONTELLA_HYPRLAND=ON` to the Linux configuration command.

To let KDE Plasma *use* another computer's monitors you also need Extra CMake Modules, KGuiAddons, plasma-wayland-protocols and, from Plasma 6.8 on, KPipeWire. On Ubuntu 26.04:

```bash
sudo apt install extra-cmake-modules libkf6guiaddons-dev plasma-wayland-protocols libxkbcommon-dev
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

### macOS

The Mac version targets **Apple Silicon and macOS 14 or later**. Install Xcode Command Line Tools with a recent SDK and Python 3 with `venv` and `pip`. From `app/`:

```bash
./macos/setup.sh
./macos/build.sh
./macos/package.sh
```

`setup.sh` downloads Qt 6.11.3 and builds OpenSSL, pkgconf, x264 and a minimal FFmpeg with H.264 and VideoToolbox. It checks the source archive hashes. The tools, downloads, staged libraries and build folder live in `~/Library/Caches/pontella-build/`. Set `PONTELLA_CACHE` to an absolute path for all three commands to relocate them. `JOBS` controls build parallelism. No administrator privileges are required.

`build.sh` builds Release and runs both CTest suites offscreen. `package.sh` collects the arm64 libraries and Qt plugins, signs the app and checks its dependencies and English and Spanish diagnostics. It creates `Pontella.app`, `Pontella-<version>-macOS-arm64.dmg` and its `.sha256` checksum in `dist/<version>/` at the repository root. Supply another directory as the first argument for a second build. Drag the app into Applications and run `/Applications/Pontella.app/Contents/MacOS/Pontella --check` for diagnostics.

The Mac app uses Qt Widgets with Cocoa and Objective-C++. Grant Local Network access. To let a peer control the Mac, grant Screen Recording and Accessibility, quit and reopen Pontella. **Mirror** uses ScreenCaptureKit. **Extend** and **Mirror and extend** create temporary displays with CoreGraphics. Remote video from a camera opens in a viewer. See the [Mac guide](macos.md) for details.

### Android viewer

The viewer in [`android/`](../android) is a lender for Android 4.4 and later. It needs a JDK, the Android SDK (platform 28, build-tools 28.0.3, platform-tools) and network access the first time to fetch Conscrypt and BouncyCastle.

```powershell
.\android\build.ps1
```

That writes `android/out/pontella-viewer.apk`. Install it over USB with `adb install -r`. On the computer, pair as usual, then choose **Use** and **Extend**. See [android/README.md](../android/README.md).

## Packages

Run these from `app/installers/`. See [app/installers/README.md](../app/installers/README.md) for details.

| System | Command | Notes |
|---|---|---|
| Windows | `.\build-installer.cmd <Qt> <OpenSSL> <FFmpeg> <compiled> <output>` | After `build.cmd`. Needs Inno Setup 7.0.2 or later. Not signed |
| macOS | `../macos/package.sh [output]` | After [setup and build](#macos). Updates are manual |
| Ubuntu | `./build-deb.sh [output]` | Once on each release: the 24.04 package doesn't work on 26.04 |
| Arch Linux | `BUILDDIR=/tmp/pontella makepkg -s` | The virtual camera needs `v4l2loopback-dkms` and your kernel headers |

If you used `install.sh` before, delete `~/.local/bin/pontella` and `~/.local/share/applications/io.github.paell0.Pontella.desktop` first. They hide the packaged ones, and KWin would refuse permission.

## Tests

```bash
QT_QPA_PLATFORM=offscreen ./tests
```

`tests/run_all.sh <program> [how many at once]` runs each test in its own process, which is much quicker. [GitHub](../.github/workflows/tests.yml) runs `run_all.sh` on Ubuntu 24.04, Ubuntu 26.04 with KDE, Windows and macOS. On macOS, `PONTELLA_TEST_JOBS=3` runs the common tests in parallel before the native CTest suite. CI checks the workflow files, contributor verification and test selection on every pull request and push to `main`.

Documentation, CLA and website notification changes need no native build. Platform-specific changes use the affected platforms. Shared application code runs on Linux, Windows and Apple Silicon. Mac-specific changes run on ARM. Intel 15 and 26 run on the nightly schedule, on published releases and on manual full runs. Unknown paths run Linux, Windows and ARM. Hyprland changes and shared integration points also run the [isolated compositor tests](hyprland.md). Closing a PR cancels outstanding Tests jobs for that PR.

After a merge, the lightweight checks still run. Native jobs can reuse a successful PR run only when the merged PR, head revision, base commit and complete Git tree match its recorded result. Missing records, API failures and differences between the tested merge and the actual merge trigger normal selection.

The required Apple Silicon check uses macOS 26. Select macOS 15 in a manual Tests run to compare queue times on the same revision. Check the time before the runner starts separately from the time spent building and testing. Mac jobs verify the installed DMG without access to the build directory. Use the manual Portable packages and Mac installers workflow for standalone release packaging.

By default the tests only use 127.0.0.1 and temporary folders. On Windows, add `-o results.txt,txt` to see the output.

| Variable | Effect |
|---|---|
| `PONTELLA_SCREENSHOTS=folder` | Saves pictures of every window, in both themes, sizes and languages |
| `PONTELLA_SERVE`, `PONTELLA_PEER` | With `tests betweenMachines`, pairs two machines through an SSH tunnel |
| `PONTELLA_REAL=seconds` | Shares real screens, with the windows out of sight and without grabbing input |
| `PONTELLA_MODE=replicar` or `mixto` | Mirror, or mirror and extend |
| `PONTELLA_MONITORS=1920x1080,1280x1024` | Pretends these are the monitors being lent |
| `PONTELLA_ALL=fake` | Simulated camera, microphone and speakers |
| `PONTELLA_VIRTUAL_MAC=1` | Opt into [temporary-display tests](macos.md#build-and-test) under Cocoa. Run `tests-mac virtualScreen mirrorVirtualScreen`, then `tests macVirtualSession` |

On macOS, `tests-mac` covers the video encoder, decoder, audio conversion, synthetic input, a private pasteboard and the camera viewer. `tests macPermissions macReceiver` exercises the permission prompts and session controls with simulated devices. For a local app smoke test, `PONTELLA_LOOPBACK=1` with `--dir <temporary-directory> --port 0` binds the listener to localhost and disables LAN announcements.

> [!WARNING]
> `PONTELLA_ALL=1` turns on the real camera and microphone and changes your clipboard, which it restores at the end. `PONTELLA_VISIBLE=seconds tests visible` takes over your screens, keyboard and mouse. Use a virtual machine.

## Translations

Source strings are in English. Translations live in [`app/i18n/`](../app/i18n) (`pontella_<lang>.ts`), which you can edit with Qt Linguist. After changing any text, run `i18n/update.sh` (needs the Qt tools, `qt6-tools` on Arch). The compiled `.qm` files are kept in the repository so that building needs nothing else.

Pontella uses the first language in your system's list that it knows, or English if it knows none. You can choose another in Settings → Language, and `pontella --lang <code>` forces one (`en`, `es`, `pt_BR`, `zh_CN`, `zh_TW`, `ja`, `de`, `fr` or `ru`).

## Code map

| File | What it does |
|---|---|
| `src/identity.*` | Own certificate and paired computers |
| `src/link.*` | One connection: greeting, pairing and session |
| `src/network.*` | Listening, announcements and the current connection |
| `src/channel.*` | A separate connection for each heavy stream |
| `src/session.*` | What is shared while connected |
| `src/capture*` | Lending side: keyboard, mouse and monitor list |
| `src/display.*` | Lending side: one FFmpeg decoder thread per monitor, OpenGL on Windows and Linux |
| `src/macos/` | AppKit input, ScreenCaptureKit, VideoToolbox, AVFoundation, AudioToolbox, NSPasteboard and temporary displays |
| `src/target*` | Using side: virtual or mirrored displays, video, keyboard and mouse (`_kwin`, `_gnome`, `_win`) |
| `src/video_linux.*`, `src/video_win.*` | Getting each display's picture and compressing it |
| `src/service_win.*`, `src/virtual_displays_win.*` | `pontella-displays`, the Windows service that creates virtual monitors |
| `src/devices*`, `src/audio_win.*` | Sound and camera, both real and virtual |
| `src/camera_dll.cpp` | The Windows 11 virtual camera |
| `src/clipboard.*` | Clipboard text and images |
| `src/files.*` | Copied files and folders: walking, sending in chunks and saving them |
| `src/notify.*` | System notifications |
| `src/bothctrl.c`, `src/wifi.c` | Small Linux helpers: both Ctrl keys and whether the local mouse or keyboard is in use, and Wi-Fi power saving |
| `src/window.*`, `src/desk.*` | Interface and the desk drawing |
| `../android/` | Android viewer that lends its screen, plays sound and draws the cursor |

## Good to know

- **Firewall.** On Windows, port 47810 is opened on private networks only. On Linux, only if `ufw` is active, and only for the networks connected at install time. For another network, run `sudo /usr/lib/pontella/pontella-system poner`.
- **Virtual monitors on Windows** come from [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) and exist only during a session. Mirroring doesn't need them. Uninstalling removes the service but leaves the driver in the Windows driver store, in case another program uses it.
- **Sound on Windows.** While using another computer's monitors, sound plays there and is muted here. The microphone needs VB-CABLE: choose *CABLE Output* in your apps, and don't use VB-CABLE as the Windows output.
- **Wayland.** No program can grab the keyboard from outside, so the windows covering the monitors do it. GNOME asks the first time. If those windows lose focus, for example when the session locks, control returns on its own.

## Versions

The version lives in `app/CMakeLists.txt`, and the packages take it from there. `main` always works; each change is made on its own branch (`feature/…`, `fix/…`) and noted under *Unreleased* in the [changelog](../CHANGELOG.md).

To release: move those notes to the new version, update `app/CMakeLists.txt` and `pkgver` in the `PKGBUILD`, commit, and tag that commit with `git tag -a v0.2.0`. A change that breaks the protocol also raises `Link::Version`.

Then put the four Windows and Linux packages in one folder and sign them with `app/installers/sign.sh <folder>`. It writes `update.json` and an identical `actualizar.json` for older clients. Upload both files to the release along with the packages, **with the same file names**. The Mac version does not use this update channel: the [Portable packages and Mac installers](../.github/workflows/mac-package.yml) workflow builds its DMG on GitHub, and you attach that file to the release too.

### Portable downloads

Run **Portable packages and Mac installers** manually for test artifacts. From main, select **Attach missing portable files** to fill an existing draft named `v<version>` before publishing. The draft must target the current main commit. Publishing also triggers a check for missing Windows, Linux and macOS portable files. Existing downloads are preserved. The upload job checks each new SHA-256 against GitHub. Generate the release checksum list after all files have been attached. No update signing key is needed for portable packages.

Build Linux AppImages from the repository root in a disposable container. The standard x86_64 package uses Ubuntu 22.04 with Qt 6.7.3 and checks that all bundled binaries require at most glibc 2.35. Set `base=26.04` for the KDE and experimental Hyprland edition. The package includes Qt plugins and checks OpenSSL. Graphics drivers, the compositor and the PipeWire server come from the host. The offline test verifies startup under Xvfb. A Wayland session is still needed for desktop sharing.

```sh
base=22.04
docker run --rm -v "$PWD:/src" -w /src ubuntu:$base bash app/installers/build-appimage.sh
docker build -t pontella-smoke --build-arg BASE=$base -f app/installers/appimage-test.Dockerfile app/installers
for mode in portable existing readonly; do
  docker run --rm --init --network none -e MODE="$mode" -v "$PWD/out:/packages:ro" pontella-smoke
done
```

Use a separate output directory per build. The **Portable packages and Mac installers** workflow also has a Linux-only test mode that never uploads to a release.

For macOS, the regular package script produces a portable ZIP per architecture alongside the DMG.

### Update signatures

Pontella looks for `releases/latest/download/update.json`, and for each system it finds the name, size and SHA-256 of the package, and an Ed25519 signature of this text:

```
pontella-actualizacion
<version>
<system: windows, ubuntu24.04, ubuntu26.04 or arch>
<sha256>
```

The public key is in `app/src/signature.h`. The private one is not in the project: it belongs to the maintainer and needs a backup, because losing it means everyone has to install the next version by hand. Pontella only announces a version that is newer than itself and correctly signed for its system. On Linux the package is installed by `pontella-update`, which runs as root through `pkexec` and checks everything again on its own copy.

To try it without the real key, change `PONTELLA_PUBLIC_KEY` and the CMake variable `PONTELLA_RELEASES_URL`, and sign with `PONTELLA_PRIVATE_KEY=<key> PONTELLA_VERSION=<version>`. Copies that were not installed from a package never look for updates.
