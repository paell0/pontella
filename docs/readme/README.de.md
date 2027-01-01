<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Nutze Monitore, Tastatur, Maus, Kamera und Ton eines anderen Computers über dein eigenes Netzwerk.</b><br>
Windows, Linux und macOS, beliebig kombinierbar. Kein Konto, keine Cloud, keine Kabel.<br>
<a href="https://pontella.app/en/"><b>pontella.app</b></a>

<br>

[English](../../README.md) · [Español](README.es.md) · **Deutsch** · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-nativ-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/Verschl%C3%BCsselung-TLS%201.3-0F766E?style=flat-square)
![Lizenz](https://img.shields.io/badge/Lizenz-GPL--3.0--or--later-2563EB?style=flat-square)
![Status](https://img.shields.io/badge/Status-in%20Entwicklung-F59E0B?style=flat-square)

**[Herunterladen](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Pontella für den Mac:** [Anleitung für Mac](../macos.md) · [Selbst bauen](../building.md#macos)

[Funktionen](#funktionen) · [Anzeigemodi](#anzeigemodi) · [Oder ein KVM-Switch?](#pontella-oder-ein-kvm-switch) · [Installation](#installation) · [Erste Schritte](#erste-schritte) · [Sicherheit](#sicherheit-und-datenschutz) · [FAQ](#häufige-fragen) · [Selbst bauen](../building.md)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Ein Laptop, über eine Brücke mit den zwei Monitoren eines anderen Computers verbunden. Ein Fenster bewegt sich gleichzeitig auf dem Laptop und dem ersten Monitor und wandert dann auf den zweiten hinüber" width="100%">
</picture>

</div>

*Pontella* ist Galicisch für „kleine Brücke“. Du hast einen guten Arbeitsplatz mit einem PC und daneben einen Laptop. Öffne Pontella auf beiden, und der Laptop nutzt die Monitore des PCs, als wären sie direkt angeschlossen, samt Tastatur, Maus, Webcam, Mikrofon und Lautsprechern. Drücke beide <kbd>Strg</kbd>-Tasten, und du bist zurück am PC.

Das klappt in beide Richtungen, und jedes unterstützte System kann beide Rollen übernehmen.

> [!NOTE]
> Pontella wird aktiv weiterentwickelt. Auf echter Hardware getestet: Windows ↔ Windows, Windows ↔ Arch Linux und macOS ↔ macOS. Ubuntu wurde bisher hauptsächlich in virtuellen Maschinen getestet.

## Funktionen

- 🖥️ **Echte zusätzliche Bildschirme.** Die Monitore des anderen Computers werden zu deinen eigenen, jeder mit eigenem Videostream. Oder [spiegle die, die du schon hast](#anzeigemodi).
- ⌨️ **Tastatur und Maus.** Sie wechseln mit dem Bild. Tasten werden nach ihrer physischen Position übertragen, sodass dein eigenes Tastaturlayout gilt.
- 🎙️ **Kamera, Mikrofon und Lautsprecher.** Kamera- und Mikrofon-Streams starten bei Bedarf. Welche Funktionen jedes System bietet, steht in der Tabelle unten.
- 📋 **Eine Zwischenablage.** Text, Bilder, Dateien und ganze Ordner beliebiger Größe. Auf einer Seite kopieren, auf der anderen einfügen. Alles über 100 MB wartet auf deine Bestätigung, und du kannst die Zwischenablage jederzeit abschalten.
- 🔒 **Von Grund auf privat.** Alles geht verschlüsselt direkt von einem Computer zum anderen. Nichts verlässt dein Netzwerk.
- 🤝 **Einmal koppeln.** Vergleiche einen sechsstelligen Code auf beiden Bildschirmen, das war’s.
- ⚡ **Hardware-Video, wenn verfügbar.** H.264 über die Grafikkarte, mit automatischem Rückfall auf den Prozessor.
- 🔁 **Macht da weiter, wo es aufgehört hat.** Bricht das Netzwerk ab, versucht es Pontella 30 Sekunden lang erneut. Es merkt sich außerdem den zuletzt genutzten Modus für jeden Computer.

## Anzeigemodi

Du wählst bei jeder Verbindung einen aus.

<table>
<tr>
<th width="33%">Erweitern</th>
<th width="33%">Spiegeln</th>
<th width="33%">Spiegeln und erweitern</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt="Beide geliehenen Monitore zeigen neue Desktops"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt="Der Monitor zeigt dasselbe wie der Laptop"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt="Der erste Monitor zeigt dasselbe wie der Laptop und der zweite einen neuen Desktop"></picture></td>
</tr>
<tr>
<td valign="top">Die geliehenen Monitore sind neue Bildschirme neben denen, die der Computer bereits hat.</td>
<td valign="top">Du siehst und steuerst den vorhandenen Bildschirm des Computers, wie bei einem Remote-Desktop.</td>
<td valign="top">Der Hauptmonitor spiegelt den Bildschirm, die übrigen erweitern ihn.</td>
</tr>
</table>

## Bildschirmfotos

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/connect-en-dark.png"><img width="100%" src="../img/connect-en-light.png" alt="Auswahl von Richtung und Anzeigemodus mit Vorschau des Arbeitsplatzes"></picture>
<br><sub>Sieh schon vor dem Verbinden, wie dein Arbeitsplatz aussehen wird</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/session-en-dark.png"><img width="100%" src="../img/session-en-light.png" alt="Eine laufende Sitzung mit dem Hinweis, dass Kamera und Mikrofon verwendet werden"></picture>
<br><sub>Du siehst immer sofort, ob Kamera oder Mikrofon aktiv sind</sub>
<br><br>

</div>

Die App folgt dem hellen oder dunklen Design deines Systems und ist auf Englisch, Spanisch, Brasilianischem Portugiesisch, Chinesisch (vereinfacht), Chinesisch (traditionell, Taiwan), Japanisch, Deutsch, Französisch und Russisch verfügbar. Sie nutzt deine Systemsprache; in den Einstellungen kannst du jederzeit eine andere wählen.

## Was wo funktioniert

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| Monitore, Tastatur und Maus verleihen | ✅ | ✅ | ✅ | ✅ |
| Die eines anderen Computers als neue Bildschirme nutzen | ✅ | ✅ | ✅ | ✅ |
| Spiegeln | ✅ | ✅ | ✅ | ✅ |
| Lautsprecher | ✅ | ✅ | ✅ | ✅ |
| Virtuelles Mikrofon | ✅ ¹ | ✅ | ✅ | — |
| Virtuelle Kamera | ✅ | ✅ ² | ✅ ² | Nur Vorschau |
| Zwischenablage | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Mikrofon unter Windows:** benötigt [VB-CABLE](https://vb-audio.com/Cable/), einen kostenlosen Treiber, den du separat installierst.</sub><br>
<sub>² **Kamera unter Linux:** benötigt das Modul `v4l2loopback`. Unter Ubuntu empfiehlt das `.deb`-Paket es, sodass `apt` es normalerweise mitinstalliert. Unter Arch ist es optional: installiere `v4l2loopback-dkms`.</sub>

Entwickelt auf Arch Linux mit Plasma 6, Ubuntu 24.04 und 26.04 mit GNOME sowie Windows 11. Unter Linux wird Wayland benötigt. Windows 10 (ab Version 1809) sollte bis auf die virtuelle Kamera funktionieren, wurde aber nicht getestet.

## Pontella oder ein KVM-Switch?

| | KVM-Switch | Pontella |
|---|:---:|:---:|
| Ein Satz Monitore, Tastatur und Maus für beide Computer | ✅ | ✅ |
| Keine zusätzliche Hardware oder Kabel | ❌ | ✅ |
| Zwischen den Computern kopieren und einfügen | ❌ | ✅ |
| Kostenlos und Open Source | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| Unkomprimiertes Bild ohne zusätzliche Verzögerung | ✅ | ❌ |

Für schnelle Spiele oder um das BIOS zu sehen, ist ein KVM-Switch weiterhin die bessere Wahl. Pontella ist dafür gedacht, an einem guten Arbeitsplatz zu arbeiten, ohne einen KVM-Switch zu kaufen oder Kabel umzustecken.

## Installation

Installiere Pontella auf **beiden** Computern. Die Pakete für Windows, Ubuntu 24.04 / 26.04, Arch Linux und macOS findest du im [aktuellen Release](https://github.com/paell0/pontella/releases/latest); außerdem kannst du [alle Releases](https://github.com/paell0/pontella/releases) ansehen oder es [selbst bauen](../building.md#packages). Nutze auf beiden Computern dieselbe Version.

**Windows**: Starte `Pontella-<version>-Windows-x64-installer.exe`. Das Installationsprogramm ist noch nicht signiert, deshalb warnt SmartScreen.

**macOS 14 oder neuer, Apple Silicon / Intel (0.4.0+):** Lade das [DMG](https://github.com/paell0/pontella/releases/latest) herunter oder [baue es selbst](../macos.md#build-and-test). Öffne es, ziehe **Pontella** in den Ordner **Programme**, wirf das Disk Image aus und starte die App. Erlaube in einem vertrauenswürdigen Netz den Zugriff auf das lokale Netzwerk und eingehende Verbindungen. Die App ist noch nicht von Apple signiert, deshalb blockiert macOS den ersten Start: Gib sie unter **Systemeinstellungen → Datenschutz & Sicherheit** frei.

- Um einen anderen Computer vom Mac aus zu bedienen, wähle **Meine verleihen**. Mit **Control + Option + Esc** kehrst du zum Mac zurück.
- Um den Mac von einem anderen Computer aus zu bedienen, öffne **Mac-Berechtigungen**, klicke auf **Bildschirmaufnahme erlauben** und **Bedienungshilfen erlauben**, starte Pontella neu und wähle **Spiegeln** oder **Erweitern**.
- Der Mac gibt Systemton weiter lokal wieder und sendet ihn an den anderen Computer. Die Kamera des anderen Computers öffnet sich in einem Fenster, das du in OBS aufnehmen kannst.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

Um ohne Verbindung zu prüfen, was dein Computer unterstützt (Linux):

```bash
pontella --check
```

## Erste Schritte

1. **Öffne Pontella auf beiden Computern** im selben Netzwerk. Beide tauchen in der Liste des jeweils anderen auf. Wenn nicht, gib die IP-Adresse ein.
2. **Kopple sie.** Prüfe, ob beide Bildschirme dieselben sechs Ziffern zeigen, und nimm auf beiden an.
3. **Verbinde dich.** Wähle zwischen *Seine Monitore nutzen* und *Meine verleihen*, suche einen Anzeigemodus aus und nimm auf dem anderen Computer an.
4. **Wechsle mit beiden <kbd>Strg</kbd>-Tasten.** Drücke linke und rechte <kbd>Strg</kbd>-Taste zusammen, um Tastatur und Maus zwischen den Computern umzuschalten. Auf einem Mac führen beide <kbd>Strg</kbd>-Tasten nur zurück zum Mac; mit **Zu „…“ wechseln** geht es zurück zum anderen Computer.

## So funktioniert es

```mermaid
flowchart LR
    subgraph L["Verleiht seine Monitore"]
        direction TB
        M["Monitore und Lautsprecher"]
        K["Tastatur und Maus"]
        C["Kamera und Mikrofon"]
    end
    subgraph U["Nutzt sie"]
        direction TB
        D["Virtuelle oder gespiegelte Bildschirme"]
        A["Deine Apps"]
    end
    D == "H.264-Video, Ton" ==> M
    K -- "Eingaben" --> A
    C -. "nur bei Verwendung" .-> A
    L <-- "Zwischenablage" --> U
```

Jeder größere Datenstrom hat seine eigene TLS-Verbindung, sodass eine große Datei die Maus nicht ausbremst. Bildschirme werden unter Linux über KWin und Mutter erstellt und unter Windows mit dem [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver). Der Mac nutzt ScreenCaptureKit zur Bildschirmaufnahme und VideoToolbox für H.264. Die Details stehen im [Protokoll](../protocol.md).

## Sicherheit und Datenschutz

- **TLS 1.3 mit eigenem Zertifikat auf jeder Seite.** Jeder Computer erzeugt seinen eigenen Schlüssel, der diesen Computer nie verlässt.
- **Koppeln schützt vor Nachahmern.** Die sechs Ziffern hängen von beiden Zertifikaten ab. Schaltet sich jemand dazwischen, stimmen die Codes nicht überein.
- **Nur gekoppelte Computer können sich verbinden**, und du wirst jedes Mal gefragt, sofern du nichts anderes einstellst.
- **Der gesteuerte Computer hat Vorrang.** Sobald du dessen eigene Maus oder Tastatur berührst, kann der andere 3 Sekunden lang nichts bewegen. Du kannst dem anderen auch mit einem Klick Maus oder Tastatur abschalten und die Monitore weiter nutzen.
- **Kamera und Mikrofon bleiben aus**, bis eine App sie nutzt, und das Fenster zeigt das in Rot an.
- **Nichts Riesiges geht versehentlich raus.** Alles über 100 MB oder 1000 Dateien wird erst gesendet, wenn du auf „Senden“ drückst, und mit einem Klick schaltest du die Zwischenablage in beide Richtungen ab.
- **Passwörter landen nicht im Verlauf der Zwischenablage**, wenn dein Passwortmanager sie als geheim markiert.
- **Updates sind signiert.** Pontella installiert eine neue Version nur, wenn du auf „Aktualisieren“ drückst und die Signatur gültig ist – ganz gleich, woher sie geladen wurde.
- **Keine Server, keine Konten, keine Telemetrie.** Das Einzige, was Pontella im Internet abfragt, ist, ob es auf GitHub eine neue Version gibt – beim Start, einmal am Tag, nach einer Sitzung und auf deinen Wunsch. Es sendet nichts über dich, und die automatische Suche lässt sich im Menü „Einstellungen“ abschalten.

Auf dem Mac sind Updates manuell und Pontella prüft nicht auf neue Versionen.

Computer geben ihren Namen und ihr System im lokalen Netzwerk bekannt, damit sie einander finden. Pontella verwendet Port **47810**, TCP und UDP.

## Häufige Fragen

<details>
<summary><b>Der andere Computer taucht nicht auf</b></summary>

Beide müssen im selben Netzwerk sein und Pontella geöffnet haben. Unter Windows muss das Netzwerk als *privat* markiert sein: Das Installationsprogramm öffnet die Firewall in öffentlichen Netzwerken nicht. Unter Linux richtet das Paket `ufw` ein, falls es aktiv ist; bei einer anderen Firewall öffne Port 47810 für TCP und UDP. Du kannst auch koppeln, indem du die IP-Adresse eingibst.
</details>

<details>
<summary><b>Kann ich es über das Internet nutzen?</b></summary>

Dafür ist es nicht gedacht. Pontella findet und verbindet Computer im selben Netzwerk und hat keine Vermittlungsserver.
</details>

<details>
<summary><b>Was ist der Unterschied zu einem Remote-Desktop oder einem Software-KVM?</b></summary>

Ein Remote-Desktop zeigt dir einen bereits vorhandenen Bildschirm. Ein Software-KVM teilt Tastatur und Maus, aber kein Bild. Pontella kann beides und verwandelt außerdem die Monitore des anderen Computers in zusätzliche Bildschirme.
</details>

<details>
<summary><b>Tastatureingaben kommen in manchen Windows-Fenstern nicht an</b></summary>

Wenn Windows der gesteuerte Computer ist, erreichen Eingaben keine Fenster mit Administratorrechten und nicht den Sperrbildschirm.
</details>

<details>
<summary><b>Funktioniert es unter X11 oder macOS?</b></summary>

Unter Linux wird Wayland benötigt. Die [macOS-Version](../macos.md) läuft auf Apple Silicon / Intel (0.4.0+). Hinweise zu Berechtigungen und Einrichtung stehen in der Anleitung.
</details>

## Dokumentation

| | |
|---|---|
| [Selbst bauen](../building.md) | Kompilieren, paketieren, testen und sich im Code zurechtfinden |
| [Mac-Anleitung](../macos.md) | Installation, Berechtigungen, Geräte und Diagnose |
| [Protokoll](../protocol.md) | Koppeln, Sitzungen, Modi und Kanäle |
| [Mitwirken](../../CONTRIBUTING.md) | Ein Problem melden oder eine Änderung vorschlagen |
| [Sicherheit](../../SECURITY.md) | Eine Sicherheitslücke vertraulich melden |
| [Änderungsprotokoll](../../CHANGELOG.md) | Was jede Version mitbringt |

Code, Kommentare und Commit-Nachrichten sind auf Englisch. Die Übersetzungen der Oberfläche liegen in [`app/i18n/`](../../app/i18n).

## Lizenz

Copyright © 2026 [paell0](https://github.com/paell0)

Pontella ist freie Software unter der [GNU General Public License](../../LICENSE), Version 3 oder nach deiner Wahl jeder neueren Version (`GPL-3.0-or-later`). Du kannst sie nutzen, verändern und weitergeben; wenn du sie verbreitest, verändert oder unverändert, musst du den Quellcode unter derselben Lizenz bereitstellen. Es gibt keinerlei Gewährleistung. Die Drittanbieter-Komponenten im Windows-Installationsprogramm behalten [ihre eigenen Lizenzen](../../app/installers/licenses/THIRD-PARTY.txt).

## Danksagung

Das Mac-Paket enthält [diese Komponenten von Drittanbietern und ihre Lizenzen](../../app/macos/THIRD-PARTY.txt).

Pontella baut auf [Qt](https://www.qt.io/), [FFmpeg](https://ffmpeg.org/), [OpenSSL](https://www.openssl.org/), [PipeWire](https://pipewire.org/), [KPipeWire](https://invent.kde.org/plasma/kpipewire), [v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) und [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) auf.

Übersetzungsfehler gefunden? [Sag Bescheid](https://github.com/paell0/pontella/issues).
