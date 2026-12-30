# Android viewer

Picture-only Pontella lender for Android 4.4 and later. The computer borrows this screen; keyboard, mouse, camera, sound and clipboard stay on the computer.

## Install

1. Enable USB debugging on the device.
2. Build the APK with `build.ps1` (Windows) or the same steps by hand: compile against API 28, min SDK 19, package Conscrypt and BouncyCastle.
3. `adb install -r out/pontella-viewer.apk`
4. Open **Pontella Viewer**. Keep it on the same network as the computer.

The first time, Pontella on the computer shows a six-digit code. Confirm the same code on both screens. After that, connect with **Use** and **Extend**. The viewer advertises the display size it reports, often 1280×800 on a projector whose panel is that size.

The debug APK is unsigned for the Play Store. Side-load it over USB.

## What it speaks

Protocol version 2, port 47810, TLS 1.3 with Conscrypt, P-256 identity, pairing and one `video` channel of Constrained Baseline H.264. See [docs/protocol.md](../docs/protocol.md).
