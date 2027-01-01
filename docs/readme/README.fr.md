<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Utilisez les moniteurs, le clavier, la souris, la caméra et le son d’un autre ordinateur via votre propre réseau.</b><br>
Windows, Linux et macOS, dans toutes les combinaisons. Sans compte, sans cloud, sans câbles.<br>
<a href="https://pontella.app/en/"><b>pontella.app</b></a>

<br>

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · **Français** · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-natif-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/chiffrement-TLS%201.3-0F766E?style=flat-square)
![Licence](https://img.shields.io/badge/licence-GPL--3.0--or--later-2563EB?style=flat-square)
![Statut](https://img.shields.io/badge/statut-en%20d%C3%A9veloppement-F59E0B?style=flat-square)

**[Télécharger](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Pontella pour Mac :** [Guide Mac](../macos.md) · [Le compiler vous-même](../building.md#macos)

[Fonctionnalités](#fonctionnalités) · [Modes d’affichage](#modes-daffichage) · [Ou un switch KVM ?](#pontella-ou-un-switch-kvm-) · [Installation](#installation) · [Premiers pas](#premiers-pas) · [Sécurité](#sécurité-et-vie-privée) · [FAQ](#questions-fréquentes) · [Compiler](../building.md)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Un portable relié par un pont aux deux moniteurs d’un autre ordinateur. Une fenêtre se déplace en même temps sur le portable et sur le premier moniteur, puis passe sur le second" width="100%">
</picture>

</div>

*Pontella* signifie « petit pont » en galicien. Vous avez un bon bureau avec un PC, et un portable à côté. Ouvrez Pontella sur les deux : le portable utilise les moniteurs du PC comme s’ils y étaient branchés, ainsi que son clavier, sa souris, sa webcam, son micro et ses haut-parleurs. Appuyez sur les deux touches <kbd>Ctrl</kbd> et vous revoilà sur le PC.

Cela fonctionne dans les deux sens, et chaque système pris en charge peut jouer l’un ou l’autre rôle.

> [!NOTE]
> Pontella est en développement actif. Testé sur du vrai matériel : Windows ↔ Windows, Windows ↔ Arch Linux et macOS ↔ macOS. Ubuntu a surtout été testé sur des machines virtuelles.

## Fonctionnalités

- 🖥️ **De vrais écrans supplémentaires.** Les moniteurs de l’autre ordinateur deviennent les vôtres, chacun avec son propre flux vidéo. Ou [dupliquez ceux que vous avez déjà](#modes-daffichage).
- ⌨️ **Clavier et souris.** Ils suivent l’image. Les touches sont transmises selon leur position physique, c’est donc votre propre disposition de clavier qui s’applique.
- 🎙️ **Caméra, micro et haut-parleurs.** Les flux de caméra et de micro démarrent à la demande. Le tableau ci-dessous indique les fonctions prises en charge par chaque système.
- 📋 **Un seul presse-papiers.** Texte, images, fichiers et dossiers entiers de n’importe quelle taille. Copiez d’un côté, collez de l’autre. Tout ce qui dépasse 100 Mo attend votre confirmation, et vous pouvez désactiver le presse-papiers à tout moment.
- 🔒 **Privé par conception.** Tout passe directement d’un ordinateur à l’autre, chiffré. Rien ne quitte votre réseau.
- 🤝 **Une seule association.** Comparez un code à six chiffres sur les deux écrans, et c’est tout.
- ⚡ **Vidéo matérielle dès que possible.** H.264 sur la carte graphique, avec bascule sur le processeur si besoin.
- 🔁 **Reprend là où vous en étiez.** Si le réseau coupe, Pontella réessaie pendant 30 secondes. Il retient aussi le dernier mode utilisé avec chaque ordinateur.

## Modes d’affichage

Vous en choisissez un à chaque connexion.

<table>
<tr>
<th width="33%">Étendre</th>
<th width="33%">Dupliquer</th>
<th width="33%">Dupliquer et étendre</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt="Les deux moniteurs empruntés affichent de nouveaux bureaux"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt="Le moniteur affiche la même chose que le portable"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt="Le premier moniteur affiche la même chose que le portable et le second un nouveau bureau"></picture></td>
</tr>
<tr>
<td valign="top">Les moniteurs empruntés sont de nouveaux écrans, à côté de ceux que l’ordinateur possède déjà.</td>
<td valign="top">Vous voyez et contrôlez l’écran que l’ordinateur possède déjà, comme un bureau à distance.</td>
<td valign="top">Le moniteur principal duplique l’écran et les autres l’étendent.</td>
</tr>
</table>

## Captures d’écran

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/connect-en-dark.png"><img width="100%" src="../img/connect-en-light.png" alt="Choix de la direction et du mode d’affichage, avec un aperçu du bureau"></picture>
<br><sub>Voyez à quoi ressemblera votre bureau avant de vous connecter</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/session-en-dark.png"><img width="100%" src="../img/session-en-light.png" alt="Une session en cours, avec un avertissement indiquant que la caméra et le micro sont utilisés"></picture>
<br><sub>Sachez toujours quand la caméra ou le micro sont allumés</sub>
<br><br>

</div>

L’application suit le thème clair ou sombre de votre système et est disponible en anglais, espagnol, portugais du Brésil, chinois simplifié, chinois traditionnel (Taïwan), japonais, allemand, français et russe. Elle utilise la langue de votre système, et vous pouvez en choisir une autre dans les Paramètres.

## Ce qui fonctionne selon le système

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| Prêter les moniteurs, le clavier et la souris | ✅ | ✅ | ✅ | ✅ |
| Utiliser ceux d’un autre ordinateur comme nouveaux écrans | ✅ | ✅ | ✅ | ✅ |
| Dupliquer | ✅ | ✅ | ✅ | ✅ |
| Haut-parleurs | ✅ | ✅ | ✅ | ✅ |
| Micro virtuel | ✅ ¹ | ✅ | ✅ | — |
| Caméra virtuelle | ✅ | ✅ ² | ✅ ² | Fenêtre de visualisation seule |
| Presse-papiers | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Micro sous Windows :** nécessite [VB-CABLE](https://vb-audio.com/Cable/), un pilote gratuit à installer séparément.</sub><br>
<sub>² **Caméra sous Linux :** nécessite le module `v4l2loopback`. Sous Ubuntu, le paquet `.deb` le recommande, donc `apt` l’installe normalement aussi. Sous Arch, il est facultatif : installez `v4l2loopback-dkms`.</sub>

Développé sous Arch Linux avec Plasma 6, Ubuntu 24.04 et 26.04 avec GNOME, et Windows 11. Sous Linux, Wayland est nécessaire. Windows 10 (1809 ou ultérieur) devrait fonctionner, sauf pour la caméra virtuelle, mais n’a pas été testé.

## Pontella ou un switch KVM ?

| | Switch KVM | Pontella |
|---|:---:|:---:|
| Un seul ensemble de moniteurs, clavier et souris pour les deux ordinateurs | ✅ | ✅ |
| Aucun matériel ni câble supplémentaire | ❌ | ✅ |
| Copier-coller entre les ordinateurs | ❌ | ✅ |
| Gratuit et open source | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| Image non compressée, sans latence ajoutée | ✅ | ❌ |

Pour les jeux rapides, ou pour afficher le BIOS, un switch KVM reste préférable. Pontella sert à travailler sur un bon bureau sans acheter de switch KVM ni rebrancher de câbles.

## Installation

Installez Pontella sur les **deux** ordinateurs. Téléchargez les paquets pour Windows, Ubuntu 24.04 / 26.04, Arch Linux et macOS depuis la [dernière version](https://github.com/paell0/pontella/releases/latest), consultez [toutes les versions](https://github.com/paell0/pontella/releases) ou [compilez-le vous-même](../building.md#packages). Utilisez la même version sur les deux.

**Windows** : lancez `Pontella-<version>-Windows-x64-installer.exe`. Il n’est pas encore signé, SmartScreen affichera donc un avertissement.

**macOS 14 ou ultérieur, Apple Silicon / Intel (0.4.0+) :** téléchargez le [DMG](https://github.com/paell0/pontella/releases/latest) ou [compilez-le vous-même](../macos.md#build-and-test). Ouvrez-le, glissez **Pontella** dans **Applications**, éjectez l’image disque et ouvrez l’application. Autorisez l’accès au réseau local et les connexions entrantes sur un réseau de confiance. L’application n’est pas encore signée par Apple, macOS bloquera donc le premier lancement : autorisez-la dans **Réglages Système → Confidentialité et sécurité**.

- Pour contrôler un autre ordinateur depuis le Mac, choisissez **Lui prêter les miens**. Appuyez sur **Control + Option + Esc** pour revenir au Mac.
- Pour contrôler le Mac depuis un autre ordinateur, ouvrez **Autorisations du Mac**, cliquez sur **Autoriser l’enregistrement de l’écran** et **Autoriser l’accessibilité**, relancez Pontella et choisissez **Dupliquer** ou **Étendre**.
- Le Mac joue le son du système localement tout en l’envoyant à l’autre ordinateur. La caméra distante s’ouvre dans une fenêtre que vous pouvez capturer dans OBS.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

Pour voir ce que votre ordinateur peut faire sans vous connecter à quoi que ce soit (Linux) :

```bash
pontella --check
```

## Premiers pas

1. **Ouvrez Pontella sur les deux ordinateurs**, sur le même réseau. Chacun apparaît dans la liste de l’autre. Sinon, saisissez son adresse IP.
2. **Associez-les.** Vérifiez que les deux écrans affichent les mêmes six chiffres et acceptez sur les deux.
3. **Connectez-vous.** Choisissez entre *Utiliser ses moniteurs* et *Lui prêter les miens*, sélectionnez un mode d’affichage et acceptez sur l’autre ordinateur.
4. **Changez avec les deux touches <kbd>Ctrl</kbd>.** Appuyez en même temps sur <kbd>Ctrl</kbd> gauche et droite pour passer le clavier et la souris d’un ordinateur à l’autre. Sur Mac, les deux touches <kbd>Ctrl</kbd> ne servent qu’à revenir au Mac ; utilisez **Passer à « … »** pour revenir à l’autre ordinateur.

## Comment ça marche

```mermaid
flowchart LR
    subgraph L["Prête ses moniteurs"]
        direction TB
        M["Moniteurs et haut-parleurs"]
        K["Clavier et souris"]
        C["Caméra et micro"]
    end
    subgraph U["Les utilise"]
        direction TB
        D["Écrans virtuels ou dupliqués"]
        A["Vos applications"]
    end
    D == "vidéo H.264, son" ==> M
    K -- "saisie" --> A
    C -. "seulement pendant l’utilisation" .-> A
    L <-- "presse-papiers" --> U
```

Chaque flux lourd dispose de sa propre connexion TLS, si bien qu’un gros fichier ne ralentit pas la souris. Les écrans sont créés avec KWin et Mutter sous Linux, et avec [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) sous Windows. Le Mac utilise ScreenCaptureKit pour capturer l’écran et VideoToolbox pour le H.264. Les détails figurent dans le [protocole](../protocol.md).

## Sécurité et vie privée

- **TLS 1.3 avec un certificat de chaque côté.** Chaque ordinateur crée sa propre clé, qui ne le quitte jamais.
- **L’association résiste aux imposteurs.** Les six chiffres dépendent des deux certificats. Si quelqu’un s’interpose, les codes ne correspondent pas.
- **Seuls les ordinateurs associés peuvent se connecter**, et votre confirmation est demandée à chaque fois, sauf si vous indiquez le contraire.
- **L’ordinateur contrôlé a la priorité.** Dès que vous touchez sa propre souris ou son clavier, l’autre ne peut plus rien faire pendant 3 secondes. Vous pouvez aussi couper la souris ou le clavier de l’autre en un clic tout en gardant les moniteurs.
- **La caméra et le micro restent éteints** tant qu’aucune application ne les utilise, et la fenêtre l’indique en rouge.
- **Rien de volumineux ne part par erreur.** Au-delà de 100 Mo ou de 1000 fichiers, l’envoi n’a lieu que si vous cliquez sur « Envoyer », et un clic désactive le presse-papiers dans les deux sens.
- **Les mots de passe restent hors de l’historique du presse-papiers** lorsque votre gestionnaire les marque comme secrets.
- **Les mises à jour sont signées.** Pontella n’installe une nouvelle version que si vous cliquez sur « Mettre à jour » et que sa signature est valide, quelle que soit sa provenance.
- **Ni serveurs, ni comptes, ni télémétrie.** La seule chose qu’il demande sur Internet est s’il existe une nouvelle version sur GitHub : au lancement, une fois par jour, à la fin d’une session et quand vous le demandez. Il n’envoie aucune donnée sur vous, et la recherche automatique peut être désactivée dans le menu Paramètres.

Sur Mac, les mises à jour sont manuelles et Pontella ne recherche pas les nouvelles versions.

Les ordinateurs annoncent leur nom et leur système sur le réseau local pour se trouver. Pontella utilise le port **47810**, en TCP et en UDP.

## Questions fréquentes

<details>
<summary><b>L’autre ordinateur n’apparaît pas</b></summary>

Les deux doivent être sur le même réseau avec Pontella ouvert. Sous Windows, le réseau doit être défini comme *privé* : l’installateur n’ouvre pas le pare-feu sur les réseaux publics. Sous Linux, le paquet configure `ufw` s’il est actif ; avec un autre pare-feu, ouvrez le port 47810 en TCP et en UDP. Vous pouvez aussi associer en saisissant l’adresse IP.
</details>

<details>
<summary><b>Puis-je l’utiliser via Internet ?</b></summary>

Il n’est pas conçu pour cela. Pontella découvre et connecte des ordinateurs sur le même réseau et ne dispose d’aucun serveur relais.
</details>

<details>
<summary><b>Quelle différence avec un bureau à distance ou un KVM logiciel ?</b></summary>

Un bureau à distance affiche un écran qui existe déjà. Un KVM logiciel partage le clavier et la souris, mais pas l’image. Pontella fait les deux et peut aussi transformer les moniteurs de l’autre ordinateur en écrans supplémentaires.
</details>

<details>
<summary><b>Le clavier n’atteint pas certaines fenêtres Windows</b></summary>

Lorsque Windows est l’ordinateur contrôlé, les entrées n’atteignent ni les fenêtres exécutées en tant qu’administrateur ni l’écran de verrouillage.
</details>

<details>
<summary><b>Est-ce que cela fonctionne sous X11 ou macOS ?</b></summary>

Sous Linux, Wayland est nécessaire. La [version macOS](../macos.md) fonctionne sur Apple Silicon / Intel (0.4.0+). Vous trouverez les autorisations et la configuration dans le guide.
</details>

## Documentation

| | |
|---|---|
| [Compilation](../building.md) | Compiler, empaqueter, tester et se repérer dans le code |
| [Guide Mac](../macos.md) | Installation, autorisations, périphériques et diagnostic |
| [Protocole](../protocol.md) | Association, sessions, modes et canaux |
| [Contribuer](../../CONTRIBUTING.md) | Signaler un problème ou proposer une modification |
| [Sécurité](../../SECURITY.md) | Signaler une faille en privé |
| [Journal des modifications](../../CHANGELOG.md) | Ce qu’apporte chaque version |

Le code, les commentaires et les messages de commit sont en anglais. Les traductions de l’interface se trouvent dans [`app/i18n/`](../../app/i18n).

## Licence

Copyright © 2026 [paell0](https://github.com/paell0)

Pontella est un logiciel libre distribué sous la [Licence publique générale GNU](../../LICENSE), version 3 ou, à votre convenance, toute version ultérieure (`GPL-3.0-or-later`). Vous pouvez l’utiliser, le modifier et le partager ; si vous le distribuez, modifié ou non, vous devez fournir le code source sous la même licence. Il est fourni sans aucune garantie. Les composants tiers inclus dans l’installateur Windows conservent [leurs propres licences](../../app/installers/licenses/THIRD-PARTY.txt).

## Remerciements

Le paquet Mac inclut [ces composants tiers et leurs licences](../../app/macos/THIRD-PARTY.txt).

Pontella s’appuie sur [Qt](https://www.qt.io/), [FFmpeg](https://ffmpeg.org/), [OpenSSL](https://www.openssl.org/), [PipeWire](https://pipewire.org/), [KPipeWire](https://invent.kde.org/plasma/kpipewire), [v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) et [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver).

Une erreur de traduction ? [Signalez-la](https://github.com/paell0/pontella/issues).
