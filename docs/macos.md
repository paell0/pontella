# Pontella on Mac

This version of Pontella for **Apple Silicon** (`arm64`) and **Intel** (`x86_64`) requires **macOS 14 or later**. It uses version 2 of the [Pontella protocol](protocol.md). It is best to install the same Pontella version on both computers.

## Install

1. Download `Pontella-<version>-macOS-arm64.dmg` (Apple Silicon) or `Pontella-<version>-macOS-x86_64.dmg` (Intel, from 0.4.0) from the [latest release](https://github.com/paell0/pontella/releases/latest), or build it as described below, and open it. Drag **Pontella** to **Applications** and eject the disk image. If you already have `Pontella.app`, you can also copy it directly.
2. Open **Pontella** from **Applications**. The app bundles Qt, FFmpeg, x264 and OpenSSL. The DMG does not install drivers or services.
3. On a trusted network, allow **Local Network** access and incoming connections for Pontella if macOS asks. Put both computers on the same network.

Pontella uses the system language. On the home screen you can choose another one in **Settings → Language**. The change applies immediately and is kept when you reopen the app.

The app is not signed by Apple yet, so macOS blocks the first launch of a downloaded copy. Check that it comes from the Pontella releases before allowing it in **System Settings → Privacy & Security → Open Anyway**. Do not disable Gatekeeper. To update, quit Pontella and replace the app. You may need to authorize it again.

## Connect

1. Open Pontella on both computers. If they do not appear in the list, type the other computer's local IP address in **Pair by IP**. Pontella uses port **47810**, UDP for announcements and TCP for connections.
2. Click **Pair**. Compare the six digits on both screens and confirm on both only if they match. Pairing is kept.
3. In **My computers**, click **Connect** and choose what you want to do **from the Mac**:

   | Goal | Option on the Mac | Permissions |
   |---|---|---|
   | See and control the other computer from the Mac | **Lend it mine** | Local Network. Camera and microphone are requested when needed. |
   | See and control the Mac from the other computer | **Use its monitors** | Local Network, Screen Recording and Accessibility. |

4. Start with **Mirror**. Click **Connect now** and accept on the computer that receives the request. Leave automatic connection unchecked if you prefer to confirm every session.
5. If the Mac lends its monitors, press **Control + Option + Esc** to return to the Mac. Both Control keys also work if the keyboard has them. **Switch to…** resumes the remote view. Switching applications releases local control. **Disconnect** or closing the main window ends the session.

### When the other computer controls the Mac

Open **Mac permissions** on the home screen or in the **Help** menu. If a permission is missing, Pontella also opens this panel when you click **Connect now** or **Accept** to share your Mac. Allow **Screen & System Audio Recording** and **Accessibility** for Pontella in **System Settings → Privacy & Security**. Quit the app completely, reopen it and connect again. Setting names vary between macOS versions.

Mirroring shares the visible content of the selected screens, including notifications. System audio is also sent to the other computer and keeps playing on the Mac. In the session window you can turn mouse, keyboard and clipboard off separately. Local keyboard and mouse input takes priority for three seconds after use. Some system shortcuts and protected screens may remain outside remote control.

**Extend** and **Mirror and extend** create temporary displays with CoreGraphics. The protocol supports up to four displays. Each Mac virtual display supports at most 16,777,216 pixels. If a display does not appear, lower the resolution on the computer lending its monitors or choose **Mirror**.

### Camera and clipboard

- **The other computer's camera:** click **View camera in a window**. Closing the viewer stops requesting video. You can capture that window from OBS.
- **The Mac's camera and microphone:** when lending its monitors, the other computer can request them. macOS asks for permission the first time. If a request fails, check Camera and Microphone in Privacy & Security and try again. Use headphones if there is echo.
- **Clipboard:** it is shared when you connect. Check what you copied on the computer lending its monitors first. On the Mac, Pontella skips items marked concealed or transient. Received files are saved temporarily in `~/Library/Caches/pontella/portapapeles/`; paste them into a permanent folder to keep them.

## Diagnostics

```bash
/Applications/Pontella.app/Contents/MacOS/Pontella --lang en --check
```

It reports encryption, both roles, permissions and Mac feature availability. It does not start a session. Terminal and Finder can have different authorizations: for the installed app, always check **Mac permissions** inside Pontella.

Identity, settings and paired computers are stored in `~/Library/Preferences/pontella/`. **Do not share `identidad.pem`**. To uninstall, end the session, revoke permissions and move the app to the Trash. Keep the preferences folder if you want to retain your pairings.

## Build and test

You need Xcode Command Line Tools with a recent SDK, Python 3 with `venv` and `pip`, and internet access to download the initial dependencies. From the repository root:

```bash
./app/macos/setup.sh
./app/macos/build.sh
./app/macos/package.sh
```

- `setup.sh` downloads the tools and Qt, verifies the SHA-256 of the pkgconf, OpenSSL, x264 and FFmpeg source archives and builds them in `~/Library/Caches/pontella-build/`. Set an absolute `PONTELLA_CACHE` path to relocate all three steps and adjust parallelism with `JOBS` (4 by default). It needs neither `sudo` nor Homebrew.
- `build.sh` builds Release and runs CTest. Automated tests use headless Qt, local connections and test data. `tests macPermissions macReceiver` checks permission prompts and the session window with simulated video and audio. `tests-mac` covers Retina, keyboard and mouse through in-memory AppKit events, video, sound, a private pasteboard and the viewer.
- `package.sh` collects binaries for the build machine’s architecture, signs and checks the bundle, verifies OpenSSL loading and creates the DMG with the Applications link. It stores the app, DMG and SHA-256 checksum in `dist/<version>/`. If they already exist, choose another folder: `./app/macos/package.sh dist/another-copy`. To verify the image, run `shasum -a 256 -c *.dmg.sha256` from the output folder.

**Optional display tests:** they require a graphical session, screen and accessibility permissions and the virtual display API. They capture only the temporary displays they create and remove them at the end. They check video, pause, color mirroring and a local session with two monitors. Keyboard and mouse events are checked in memory without posting them to the desktop. These tests do not capture sound or save images. ScreenCaptureKit needs the Cocoa event loop.

```bash
QT_QPA_PLATFORM=cocoa PONTELLA_VIRTUAL_MAC=1 \
  "${PONTELLA_CACHE:-$HOME/Library/Caches/pontella-build}/build-macos/tests-mac" virtualScreen mirrorVirtualScreen
QT_QPA_PLATFORM=cocoa PONTELLA_VIRTUAL_MAC=1 \
  "${PONTELLA_CACHE:-$HOME/Library/Caches/pontella-build}/build-macos/tests" macVirtualSession
```

**Testing between computers:** check keyboard and mouse in both directions, audio capture and playback, and the camera. A device showing up in diagnostics only means it is available.

[Third-party components and licenses](../app/macos/THIRD-PARTY.txt) · [Application notes (Spanish)](../app/README.es.md) · [English build notes](building.md#macos)
