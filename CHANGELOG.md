# Changelog

Notable changes to Pontella, following [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning](https://semver.org/). While it is at 0.x, a new minor version may not connect to older ones: update both computers.

## [Unreleased]

### Added

- An Android viewer that lends its screen so a computer can use it as an extra display. Keyboard and mouse stay on the computer. The viewer plays the computer's sound and draws the live cursor. Built for Android 4.4 and later.

### Changed

- Discovery and greetings recognize `android`. Windows encodes Constrained Baseline H.264 for that peer, sends the cursor separately, and opens video and sound channels.

### Fixed

- Android viewer: the pairing code disagreed with the computer about half the time, because the six digits were taken from a signed 64-bit remainder.
- Android viewer: after both sides confirmed the pairing code, the viewer closed the connection before the computer received the confirmation.
- Android viewer: confirming the pairing code from the UI thread broke the TLS connection on Android 4.4, so the computer never stored the pairing.
- Android viewer: the picture lagged because the decoder waited on the codec and the computer kept sending frames faster than the projector could show them.
- Android viewer: the picture stayed behind the computer because old frames waited in the capture, network and decoder queues.
- Android viewer: moving the mouse still showed up late on the projector, because the hardware decoder holds several pictures. The cursor is now drawn on the projector as soon as it moves, the computer sends at most 25 pictures a second, and sound is delayed to stay with the picture.
- Android viewer: movies hitch because decode waited on the video socket, a large frame paused the picture, and the projector sometimes showed two pictures and then a hold. The viewer now reads and decodes on separate threads and shows one picture on a steady clock, and the computer keeps sending through those larger frames.

## [0.4.1] - 2027-01-02

### Fixed

- On macOS, wait for the real display dimensions before presenting or capturing video. This fixes a black mirror window on Intel Macs when a new display initially reports a size of 1 × 1.
- The standard Linux AppImage now starts on Ubuntu 22.04 and 24.04, including offline. The Ubuntu 26.04 build retains KDE and experimental Hyprland support.

### Changed

- AppImage filenames no longer include Linux. The standard build ends in `x86_64.AppImage` and the Ubuntu 26.04 build in `x86_64_26.04.AppImage`.
- Isolate latency tests on Intel Macs and wait for canceled transfers to finish cleaning up before checking files.

## [0.4.0] - 2027-01-01

On first launch, Pontella renames existing profile files in place. Your identity, trusted computers, display layout and settings are preserved. No reinstall is needed.

### Added

- Portable macOS ZIPs for Apple Silicon and Intel and Linux AppImages for Ubuntu 24.04 and 26.04 keep their data alongside the app.
- A portable Windows ZIP keeps settings, paired computers and temporary clipboard files in a private `Data` folder next to the executable.
- Experimental [Hyprland display and input support](docs/hyprland.md), included in the Arch Linux and Ubuntu 26.04 packages. Requires Hyprland 0.57.2 or newer.
- The Mac app can also be built for Intel Macs (macOS 14+), with its own `x86_64` disk image.
- Connect using the direction and display mode of your last successful outgoing connection, or choose **Change mode** to review them first.
- See this computer's local IPv4 address on the home screen. Hover over it for other addresses.

### Changed

- Select a computer to see its status and actions together. Numbered screens show which displays mirror each other. Review what you share before connecting.
- The session view groups input and clipboard controls alongside camera and microphone activity. Incoming requests explain where to turn confirmation back on.

### Fixed

- Something copied while clipboard sharing is off can no longer be sent by turning it back on right away.
- Linux: when the other computer blocks its camera, the message no longer blames Windows if it is a Mac or Linux.
- Copying a file with a very long name in Japanese, Chinese or another non-Latin alphabet to a Linux or Mac computer no longer fails.
- Mac with a European keyboard: the keys left of 1 and next to left Shift (º and < on a Spanish one) are no longer swapped.

## [0.3.2] - 2026-12-30

It still connects to 0.3.1, 0.3.0 and 0.2.x.

### Added

- A Help menu for reporting problems and checking the version. Windows and Linux packages also let you check for updates on demand.
- Seven more interface languages: Brazilian Portuguese, Simplified Chinese, Traditional Chinese (Taiwan), Japanese, German, French and Russian (also in the Windows installer and Linux desktop entry).
- A Settings menu, where you can choose the language instead of using your system's.
- macOS support for Apple Silicon (macOS 14+), with a self-contained app and DMG. Includes mirroring, keyboard and mouse control, clipboard, system audio, camera and microphone sharing, extended desktop and a Mac permissions panel.
- On the Mac, the remote camera opens in a viewer. Press Control + Option + Esc to return to the Mac when lending its monitors.

### Changed

- Windows and Linux packages check for a new version when a session ends, on startup and once a day. The switch to turn automatic checks off is now in the Settings menu.
- Large clipboard messages are sent in chunks from shared buffers and read incrementally. Video queues have a byte limit per monitor.
- Discovery and greetings recognize `macos` while retaining protocol version 2.

### Fixed

- Windows: after updating, the taskbar could keep showing the previous icon.
- Windows: if a monitor's video dropped while the network was congested, its picture could stay frozen until you reconnected.

## [0.3.1] - 2026-12-29

It still connects to 0.3.0 and 0.2.x.

### Changed

- The window opens bigger, so everything fits without scrolling. You can still make it smaller.

### Fixed

- Windows: the title bar shows Pontella's logo instead of a generic icon, and the small sizes of the icon use the real logo.
- If Pontella can't check for a new version, it tries again in 30 seconds instead of the next day. On a freshly installed Windows, the first try always failed.

## [0.3.0] - 2026-12-28

It still connects to 0.2.x.

### Added

- Pontella updates itself. It tells you when there is a new version, and one click downloads it, checks its signature, installs it and opens Pontella again. Never during a session, and you can turn it off with "Look for new versions". Computers on 0.2.1 or earlier need to install this version by hand.

### Security

- "Don't ask again" now covers only what you accepted. Before, letting a computer use your monitors without asking also let it control yours without asking. Permissions given in earlier versions no longer count: you will be asked once more.
- My computers shows who can connect without asking, and lets you take it back.
- Someone on your network who keeps asking to pair has to wait longer each time, and no longer keeps out the computers you already paired.
- Connection requests can't be accepted in the first instant after they appear, in case you were about to click there.
- Only computers on private networks, or on your own, can reach Pontella.
- A paired computer can no longer fill up the memory by sending files faster than they can be saved.
- Windows: OpenSSL 3.5.10 and Qt 6.12.1, instead of versions that no longer get security fixes. Control Flow Guard and shadow stacks are on.
- Windows: it always installs in Program Files, where only administrators can change it.

## [0.2.1] - 2026-12-28

### Fixed

- The Ubuntu 26.04 package can use another computer's monitors on KDE Plasma. In 0.2.0 it could only lend.

## [0.2.0] - 2026-12-28

Protocol 2: it does not connect to 0.1.0.

### Added

- Copy whole folders, with everything inside them.
- Transfer progress, with a cancel button on both computers and a system notification when a long one is ready to paste.
- A clipboard switch, next to the mouse and keyboard ones. It works in both directions.

### Changed

- Files of any size: they are written to disk as they arrive. The 100 MB limit is gone.
- Anything over 100 MB or 1000 items waits until you press "Send".
- What you turn off stays off when a dropped connection comes back.

## [0.1.0] - 2026-12-28

First version of the app for any mix of Windows, Ubuntu and KDE.

### Added

- Borrow or lend monitors, keyboard and mouse. Extend, mirror, or both.
- Sound, microphone, camera and clipboard. The camera and the microphone are only on while something uses them.
- Pairing with a six-digit code, over TLS 1.3.
- Whoever is at the controlled computer comes first, and can turn off the other's mouse or keyboard.
- Installers for Windows, Ubuntu and Arch. English and Spanish.

[Unreleased]: https://github.com/paell0/pontella/compare/v0.4.1...HEAD
[0.4.1]: https://github.com/paell0/pontella/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/paell0/pontella/compare/v0.3.2...v0.4.0
[0.3.2]: https://github.com/paell0/pontella/compare/v0.3.1...v0.3.2
[0.3.1]: https://github.com/paell0/pontella/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/paell0/pontella/compare/v0.2.1...v0.3.0
[0.2.1]: https://github.com/paell0/pontella/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/paell0/pontella/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/paell0/pontella/releases/tag/v0.1.0
