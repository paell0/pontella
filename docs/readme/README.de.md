<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Nutze Monitore, Tastatur, Maus, Kamera und Ton eines anderen Computers über dein eigenes Netzwerk.</b><br>
Windows und Linux, beliebig kombiniert. Kein Konto, keine Cloud, keine Kabel.

[English](../../README.md) · [Español](README.es.md) · **Deutsch** · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

**[Herunterladen](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Ein Laptop, über eine Brücke mit den zwei Monitoren eines anderen Computers verbunden" width="100%">
</picture>

</div>

*Pontella* ist Galicisch für „kleine Brücke“. Du hast einen guten Arbeitsplatz mit einem PC und daneben einen Laptop. Öffne Pontella auf beiden, und der Laptop nutzt die Monitore des PCs, als wären sie direkt angeschlossen, samt Tastatur, Maus, Webcam, Mikrofon und Lautsprechern. Drücke beide <kbd>Ctrl</kbd>-Tasten, und du bist zurück am PC.

> [!NOTE]
> Dies ist eine Kurzfassung. Die vollständige Dokumentation gibt es auf [Englisch](../../README.md).

## Funktionen

- **Echte zusätzliche Bildschirme.** Die Monitore des anderen Computers werden zu deinen eigenen.
- **Tastatur und Maus.** Sie wechseln mit dem Bild, und dein eigenes Tastaturlayout gilt weiter.
- **Kamera, Mikrofon und Lautsprecher.** Jede App kann sie verwenden. Kamera und Mikrofon sind nur an, solange eine App sie nutzt.
- **Eine Zwischenablage.** Text, Bilder, Dateien und ganze Ordner: hier kopieren, dort einfügen.
- **Privat.** Alles geht verschlüsselt direkt von einem Computer zum anderen.

## Anzeigemodi

<table>
<tr>
<th width="33%">Erweitern</th>
<th width="33%">Gespiegelt</th>
<th width="33%">Spiegeln und erweitern</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt=""></picture></td>
</tr>
<tr>
<td valign="top">Die Monitore sind neue Bildschirme neben den vorhandenen.</td>
<td valign="top">Du siehst und steuerst den vorhandenen Bildschirm.</td>
<td valign="top">Der Hauptmonitor spiegelt, die übrigen erweitern.</td>
</tr>
</table>

## Installation

Installiere auf **beiden** Computern dieselbe Version. Alle Pakete findest du unter [Releases](https://github.com/paell0/pontella/releases/latest).

**Windows**: Starte `Pontella-<version>-instalador.exe`. Das Installationsprogramm ist noch nicht signiert, deshalb warnt SmartScreen.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

## Erste Schritte

1. **Öffne Pontella auf beiden Computern** im selben Netzwerk. Taucht der andere nicht auf, gib seine IP-Adresse ein.
2. **Kopple sie.** Prüfe, ob beide Bildschirme dieselben sechs Ziffern zeigen, und nimm auf beiden an.
3. **Verbinde dich.** Wähle, wer seine Monitore verleiht, und einen Anzeigemodus. Nimm dann auf dem anderen Computer an.
4. **Wechsle mit beiden <kbd>Ctrl</kbd>-Tasten.** Linke und rechte <kbd>Ctrl</kbd>-Taste zusammen schalten Tastatur und Maus um.

## Sicherheit und Datenschutz

- Verschlüsselt mit TLS 1.3. Nur gekoppelte Computer können sich verbinden.
- Keine Server, keine Konten, keine Telemetrie. Pontella fragt nur bei GitHub nach neuen Versionen, und die automatische Suche lässt sich abschalten.
- Updates sind signiert und werden nur installiert, wenn du es willst.

## Gut zu wissen

- Pontella ist noch in Entwicklung.
- Unter Linux wird Wayland benötigt (KDE Plasma 6 oder GNOME). X11 und macOS werden nicht unterstützt.
- Der Computer, der seine Monitore verleiht, muss eingeschaltet sein.
- Das Mikrofon unter Windows braucht [VB-CABLE](https://vb-audio.com/Cable/), die Kamera unter Linux `v4l2loopback`.
- Für schnelle Spiele ist ein KVM-Switch die bessere Wahl.

Freie Software unter der [GPL-3.0-or-later](../../LICENSE). Übersetzungsfehler gefunden? [Sag Bescheid](https://github.com/paell0/pontella/issues).
