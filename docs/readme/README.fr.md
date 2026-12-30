<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Utilisez les moniteurs, le clavier, la souris, la caméra et le son d’un autre ordinateur via votre propre réseau.</b><br>
Windows et Linux, dans toutes les combinaisons. Sans compte, sans cloud, sans câbles.

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · **Français** · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

**[Télécharger](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Un portable relié par un pont aux deux moniteurs d’un autre ordinateur" width="100%">
</picture>

</div>

*Pontella* signifie « petit pont » en galicien. Vous avez un bon bureau avec un PC, et un portable à côté. Ouvrez Pontella sur les deux : le portable utilise les moniteurs du PC comme s’ils y étaient branchés, ainsi que son clavier, sa souris, sa webcam, son micro et ses haut-parleurs. Appuyez sur les deux touches <kbd>Ctrl</kbd> et vous revoilà sur le PC.

> [!NOTE]
> Ceci est une version courte. La documentation complète est disponible en [anglais](../../README.md).

## Fonctionnalités

- **De vrais écrans supplémentaires.** Les moniteurs de l’autre ordinateur deviennent les vôtres.
- **Clavier et souris.** Ils suivent l’image, et votre propre disposition de clavier s’applique.
- **Caméra, micro et haut-parleurs.** Toutes les applications peuvent les utiliser. La caméra et le micro ne s’allument que lorsqu’une application s’en sert.
- **Un seul presse-papiers.** Texte, images, fichiers et dossiers entiers : copiez d’un côté, collez de l’autre.
- **Privé.** Tout passe directement d’un ordinateur à l’autre, chiffré.

## Modes d’affichage

<table>
<tr>
<th width="33%">Étendre</th>
<th width="33%">Dupliqué</th>
<th width="33%">Dupliquer et étendre</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt=""></picture></td>
</tr>
<tr>
<td valign="top">Les moniteurs sont de nouveaux écrans, à côté de ceux que vous avez déjà.</td>
<td valign="top">Vous voyez et contrôlez l’écran existant.</td>
<td valign="top">Le moniteur principal duplique l’écran, les autres l’étendent.</td>
</tr>
</table>

## Installation

Installez la même version sur les **deux** ordinateurs. Tous les paquets sont dans les [versions publiées](https://github.com/paell0/pontella/releases/latest).

**Windows** : lancez `Pontella-<version>-instalador.exe`. Il n’est pas encore signé, SmartScreen affichera donc un avertissement.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

## Premiers pas

1. **Ouvrez Pontella sur les deux ordinateurs**, sur le même réseau. Si l’autre n’apparaît pas, saisissez son adresse IP.
2. **Associez-les.** Vérifiez que les deux écrans affichent les mêmes six chiffres et acceptez sur les deux.
3. **Connectez-vous.** Choisissez qui prête ses moniteurs et un mode d’affichage, puis acceptez sur l’autre ordinateur.
4. **Changez avec les deux touches <kbd>Ctrl</kbd>.** Appuyez en même temps sur <kbd>Ctrl</kbd> gauche et droite pour passer le clavier et la souris d’un ordinateur à l’autre.

## Sécurité et vie privée

- Chiffrement TLS 1.3. Seuls les ordinateurs associés peuvent se connecter.
- Ni serveurs, ni comptes, ni télémétrie. Pontella demande seulement à GitHub s’il existe une nouvelle version, et la recherche automatique peut être désactivée.
- Les mises à jour sont signées et ne s’installent que si vous le demandez.

## Bon à savoir

- Pontella est encore en développement.
- Sous Linux, Wayland est nécessaire (KDE Plasma 6 ou GNOME). X11 et macOS ne sont pas pris en charge.
- L’ordinateur qui prête ses moniteurs doit être allumé.
- Le micro sous Windows nécessite [VB-CABLE](https://vb-audio.com/Cable/), et la caméra sous Linux `v4l2loopback`.
- Pour les jeux rapides, un switch KVM reste préférable.

Logiciel libre sous [GPL-3.0-or-later](../../LICENSE). Une erreur de traduction ? [Signalez-la](https://github.com/paell0/pontella/issues).
