<div align="center">

# Pontella

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/img/logo-dark.png">
  <img src="docs/img/logo-light.png" alt="Pontella" width="380">
</picture><br>

<b>Borrow another computer's monitors, keyboard, mouse, camera and sound over your own network.</b><br>
Windows, Linux and macOS. No account, no cloud, no cables.<br>
<a href="https://pontella.app/en/"><b>pontella.app</b></a>

<br>

**English** · [Español](docs/readme/README.es.md) · [Deutsch](docs/readme/README.de.md) · [Français](docs/readme/README.fr.md) · [Português (Brasil)](docs/readme/README.pt-BR.md) · [Русский](docs/readme/README.ru.md) · [日本語](docs/readme/README.ja.md) · [简体中文](docs/readme/README.zh-CN.md) · [繁體中文](docs/readme/README.zh-TW.md)

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-native-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/encryption-TLS%201.3-0F766E?style=flat-square)
![License](https://img.shields.io/badge/license-GPL--3.0--or--later-2563EB?style=flat-square)
![Status](https://img.shields.io/badge/status-in%20development-F59E0B?style=flat-square)

**[Download the latest stable version](https://pontella.app/#descargar)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Pontella for Mac:** [Mac guide](docs/macos.md) · [Build it yourself](docs/building.md#macos)

[Features](#features) · [Display modes](#display-modes) · [Or a KVM switch?](#pontella-or-a-kvm-switch) · [Install](#install) · [Getting started](#getting-started) · [Security](#security-and-privacy) · [FAQ](#faq) · [Build](docs/building.md)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="docs/img/hero-dark.webp">
  <img src="docs/img/hero-light.webp" alt="A laptop connected by a bridge to another computer's two monitors. A window moves at the same time on the laptop and on the first monitor, and then crosses over to the second one" width="100%">
</picture>

</div>

*Pontella* (pon-TEH-yah) is Galician for a small bridge. You have a good desk with a PC, and a laptop next to it. Open Pontella on both and the laptop can use the PC's monitors as if they were plugged into it, along with its keyboard, mouse, webcam, microphone and speakers. Press both <kbd>Ctrl</kbd> keys and you are back on the PC.

It works both ways, and any supported system can play either part.

> [!NOTE]
> Pontella is in active development. Tested on real hardware: Windows ↔ Windows, Windows ↔ Arch Linux and macOS ↔ macOS. Ubuntu has been tested mostly on virtual machines.

## Features

- 🖥️ **Real extra displays.** The other computer's monitors become displays of yours, each with its own video stream. Or [mirror the ones you have](#display-modes).
- ⌨️ **Keyboard and mouse.** They travel with the picture. Keys go by physical position, so your own layout applies.
- 🎙️ **Camera, microphone and speakers.** Camera and microphone streams start on demand. See the [device support table](#what-works-where) for each system.
- 📋 **One clipboard.** Text, images, files and whole folders of any size. Copy on one side, paste on the other. Anything over 100 MB waits until you say so, and you can turn the clipboard off at any time.
- 🔒 **Private by design.** Everything goes straight from one computer to the other, encrypted. Nothing leaves your network.
- 🤝 **Pair once.** Compare a six-digit code on both screens, and that's it.
- ⚡ **Hardware video when available.** H.264 on the graphics card, with a fallback to the processor.
- 🔁 **Picks up where it left off.** If the network drops, Pontella retries for 30 seconds. It also remembers the mode you last used with each computer.

## Display modes

You choose one each time you connect.

<table>
<tr>
<th width="33%">Extend</th>
<th width="33%">Mirror</th>
<th width="33%">Mirror and extend</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/mode-extend-dark.svg"><img src="docs/img/mode-extend-light.svg" alt="Both borrowed monitors show new desktops"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/mode-mirror-dark.svg"><img src="docs/img/mode-mirror-light.svg" alt="The monitor shows the same as the laptop"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/mode-both-dark.svg"><img src="docs/img/mode-both-light.svg" alt="The first monitor shows the same as the laptop and the second a new desktop"></picture></td>
</tr>
<tr>
<td valign="top">The borrowed monitors are new displays, next to the ones the computer already has.</td>
<td valign="top">You see and control the screen the computer already has, like a remote desktop.</td>
<td valign="top">The main monitor mirrors the screen and the rest extend it.</td>
</tr>
</table>

## Screenshots

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/connect-en-dark.png"><img width="100%" src="docs/img/connect-en-light.png" alt="Choosing direction and display mode, with a preview of the desk"></picture>
<br><sub>See how your desk will look before connecting</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/session-en-dark.png"><img width="100%" src="docs/img/session-en-light.png" alt="A session in progress, with a warning that the camera and microphone are in use"></picture>
<br><sub>Always know when the camera or microphone is on</sub>
<br><br>

</div>

The app follows your system's light or dark theme, and is available in English, Spanish, Brazilian Portuguese, Simplified Chinese, Traditional Chinese (Taiwan), Japanese, German, French and Russian. It uses your system's language, and you can choose another in Settings.

## What works where

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| Lend monitors, keyboard and mouse | ✅ | ✅ | ✅ | ✅ |
| Use another computer's, as new displays | ✅ | ✅ | ✅ | ✅ |
| Mirror | ✅ | ✅ | ✅ | ✅ |
| Speakers | ✅ | ✅ | ✅ | ✅ |
| Virtual microphone | ✅ ¹ | ✅ | ✅ | — |
| Virtual camera | ✅ | ✅ ² | ✅ ² | Viewer only |
| Clipboard | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Microphone on Windows:** needs [VB-CABLE](https://vb-audio.com/Cable/), a free driver you install separately.</sub><br>
<sub>² **Camera on Linux:** needs the `v4l2loopback` module. On Ubuntu, the `.deb` package recommends it, so `apt` normally installs it too. On Arch it is optional: install `v4l2loopback-dkms`.</sub>

Experimental [Hyprland support](docs/hyprland.md) is included in the Arch Linux and Ubuntu 26.04 packages from 0.4.0 (Hyprland 0.57.2 or later).

Developed on Arch Linux with Plasma 6, Ubuntu 24.04 and 26.04 with GNOME, and Windows 11. On Linux it needs Wayland. Windows 10 (1809 or later) should work, except for the virtual camera, but has not been tested.

## Pontella or a KVM switch?

| | KVM switch | Pontella |
|---|:---:|:---:|
| One set of monitors, keyboard and mouse for both computers | ✅ | ✅ |
| No extra hardware or cables | ❌ | ✅ |
| Copy and paste between computers | ❌ | ✅ |
| Free and open source | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| Uncompressed picture, no added delay | ✅ | ❌ |

For fast games, or to see the BIOS, a KVM switch is still the better choice. Pontella is for working on a good desk without buying one or moving cables.

## Install

Install Pontella on **both** computers. [Download the latest release](https://github.com/paell0/pontella/releases/latest) or [build it yourself](docs/building.md#packages). Use the same version on both.

**Windows**: run `Pontella-<version>-Windows-x64-installer.exe`. It is not signed yet, so SmartScreen will warn you.

**Windows portable**: extract the entire ZIP into a private, writable folder and open `Pontella.exe`. Keep `Data` private when moving or updating the app. You can lend monitors and mirror Windows. Extending Windows and registering the virtual camera require the full installer.

**Linux and macOS portable editions**. Use a private, writable folder. On macOS, extract the ZIP for your chip, move the entire folder before launching and grant permissions on each Mac. On Linux, use the x86_64 AppImage on Ubuntu 22.04 or newer, mark it executable and open it on Wayland. For KDE and experimental Hyprland support use the 26.04 build on Ubuntu 26.04. The older 0.4.0 downloads require the Ubuntu version in their filename. KDE may require the installed package for control. Virtual camera and system integration still need host setup. Keep `Data` private and move it with the app when updating manually. If the AppImage folder is read-only and has no `Data` directory, Pontella uses `$XDG_DATA_HOME/pontella-appimage/Data` (normally `~/.local/share/pontella-appimage/Data`). This profile stays on that computer. To take it with you, copy it beside the AppImage as `Data` in a private writable folder before opening it there.

**macOS 14 or later, Apple Silicon / Intel (0.4.0+):** download the [DMG](https://github.com/paell0/pontella/releases/latest) or [build it from source](docs/macos.md#build-and-test). Open it, drag **Pontella** to **Applications**, eject the disk image and open the app. Allow Local Network access and incoming connections on a trusted network. It is not signed by Apple yet, so macOS will block the first launch: allow it in **System Settings → Privacy & Security**.

- To control another computer from the Mac, choose **Lend it mine**. Press **Control + Option + Esc** to return to the Mac. Use **Switch to…** to resume.
- To control the Mac from another computer, open **Mac permissions**, click **Allow screen recording** and **Allow accessibility**, then quit and reopen Pontella. Choose **Use its monitors** and either **Mirror** or **Extend**.
- The Mac plays system sound locally while sending it to the other computer. To receive a remote camera, open its viewer, which you can capture in OBS.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

To see what your computer can do without connecting to anything (Linux):

```bash
pontella --check
```

## Getting started

1. **Open Pontella on both computers**, on the same network. Each one appears in the other's list. If it doesn't, type its IP address.
2. **Pair them.** Check that both screens show the same six digits and accept on both.
3. **Connect.** Choose whether to *use its monitors* or *lend it yours*, pick a display mode, and accept on the other computer.
4. **Switch with both <kbd>Ctrl</kbd> keys.** Press left and right <kbd>Ctrl</kbd> together to move your keyboard and mouse between computers. On Mac, both <kbd>Ctrl</kbd> keys only return to the Mac; use **Switch to…** to go back to the other computer.

## How it works

```mermaid
flowchart LR
    subgraph L["Lends its monitors"]
        direction TB
        M["Monitors and speakers"]
        K["Keyboard and mouse"]
        C["Camera and microphone"]
    end
    subgraph U["Uses them"]
        direction TB
        D["Virtual or mirrored displays"]
        A["Your apps"]
    end
    D == "H.264 video, sound" ==> M
    K -- "input" --> A
    C -. "only while in use" .-> A
    L <-- "clipboard" --> U
```

Each heavy stream has its own TLS connection, so a large file doesn't hold up the mouse. Displays are created with KWin and Mutter on Linux, and with [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) on Windows. The Mac uses ScreenCaptureKit for capture and VideoToolbox for H.264. The details are in the [protocol](docs/protocol.md).

## Security and privacy

- **TLS 1.3 with a certificate on each side.** Each computer creates its own key, and it never leaves that computer.
- **Pairing resists impostors.** The six digits depend on both certificates. If someone gets in between, the codes don't match.
- **Only paired computers can connect**, and you are asked each time unless you say otherwise.
- **The computer being controlled comes first.** As soon as you touch its own mouse or keyboard, the other one can't move anything until 3 seconds have passed. You can also turn off its mouse or its keyboard with one click and keep the monitors.
- **Camera and microphone stay off** until an app uses them, and the window shows it in red.
- **Nothing huge leaves by accident.** Over 100 MB or 1000 files are only sent when you press "Send", and one click turns the clipboard off in both directions.
- **Passwords stay out of clipboard history** when your password manager marks them as secret.
- **Updates are signed.** Pontella installs a new version only if you press "Update" and its signature is valid, wherever it was downloaded from.
- **No servers, no accounts, no telemetry.** The only thing it asks the internet is whether there is a new version, on GitHub, when it opens, once a day, when a session ends and when you ask it to. It sends nothing about you, and you can turn the automatic checks off in the Settings menu.

On Mac, updates are manual and Pontella does not check for new versions.

Computers announce their name and system on the local network so they can find each other. Pontella uses port **47810**, TCP and UDP.

## FAQ

<details>
<summary><b>The other computer doesn't show up</b></summary>

Both need to be on the same network with Pontella open. On Windows, the network must be marked as *private*: the installer doesn't open the firewall on public ones. On Linux, the package configures `ufw` if it is active; with any other firewall, open port 47810, TCP and UDP. You can also pair by typing the IP address.
</details>

<details>
<summary><b>Can I use it over the internet?</b></summary>

It isn't designed for that. Pontella finds and connects computers on the same network and has no relay servers.
</details>

<details>
<summary><b>How is it different from a remote desktop or a software KVM?</b></summary>

A remote desktop shows you a screen that already exists. A software KVM shares the keyboard and mouse, but not the picture. Pontella does both, and can also turn the other computer's monitors into additional displays.
</details>

<details>
<summary><b>The keyboard doesn't reach some Windows windows</b></summary>

When Windows is the computer being controlled, input doesn't reach windows running as administrator or the lock screen.
</details>

<details>
<summary><b>Does it work on X11 or macOS?</b></summary>

Linux requires Wayland. The [macOS version](docs/macos.md) runs on Apple Silicon / Intel (0.4.0+). See [Install](#install) for permissions and setup.
</details>

## Documentation

| | |
|---|---|
| [Building](docs/building.md) | Compile, package, test and find your way around the code |
| [Mac guide](docs/macos.md) | Installation, permissions, devices and troubleshooting |
| [Protocol](docs/protocol.md) | Pairing, sessions, modes and channels |
| [Contributing](CONTRIBUTING.md) | Report a problem or propose a change |
| [Security](SECURITY.md) | Report a vulnerability in private |
| [Changelog](CHANGELOG.md) | What each version brings |

Code, comments and commit messages are in English. Interface translations live in [`app/i18n/`](app/i18n).

## License

Copyright © 2026 [paell0](https://github.com/paell0)

Pontella is free software under the [GNU General Public License](LICENSE), version 3 or, at your option, any later version (`GPL-3.0-or-later`). You can use, change and share it; if you distribute it, modified or not, you must provide the source under the same license. It comes with no warranty. The third-party components in the Windows installer keep [their own licenses](app/installers/licenses/THIRD-PARTY.txt).

## Acknowledgements

The Mac package includes [these third-party components and licenses](app/macos/THIRD-PARTY.txt).

Pontella is built on [Qt](https://www.qt.io/), [FFmpeg](https://ffmpeg.org/), [OpenSSL](https://www.openssl.org/), [PipeWire](https://pipewire.org/), [KPipeWire](https://invent.kde.org/plasma/kpipewire), [v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) and [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver).
