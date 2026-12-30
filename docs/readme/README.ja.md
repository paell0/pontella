<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>別のコンピューターのモニター、キーボード、マウス、カメラ、音声を、自分のネットワーク経由で使えます。</b><br>
Windows と Linux を自由に組み合わせられます。アカウントもクラウドもケーブルも不要です。

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · **日本語** · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

**[ダウンロード](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="別のコンピューターの 2 台のモニターと橋でつながったノートパソコン" width="100%">
</picture>

</div>

*Pontella* はガリシア語で「小さな橋」という意味です。机には PC、その横にはノートパソコン。両方で Pontella を開くと、ノートパソコンから PC のモニターを直接つないだように使えます。キーボード、マウス、ウェブカメラ、マイク、スピーカーも一緒に使えます。左右の <kbd>Ctrl</kbd> キーを同時に押せば PC に戻ります。

> [!NOTE]
> これは簡易版です。詳しいドキュメントは[英語版](../../README.md)をご覧ください。

## 機能

- **本物の追加ディスプレイ。** 相手のモニターが自分のディスプレイになります。
- **キーボードとマウス。** 映像と一緒に切り替わり、自分のキー配列がそのまま使えます。
- **カメラ、マイク、スピーカー。** どのアプリからも使えます。カメラとマイクは、アプリが使っている間だけオンになります。
- **クリップボードを共有。** テキスト、画像、ファイル、フォルダーを、片方でコピーしてもう片方に貼り付けられます。
- **プライバシー重視。** データはすべて暗号化され、コンピューター間で直接やり取りされます。

## 表示モード

<table>
<tr>
<th width="33%">拡張</th>
<th width="33%">複製</th>
<th width="33%">複製して拡張</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt=""></picture></td>
</tr>
<tr>
<td valign="top">モニターが、今あるディスプレイに加わる新しいディスプレイになります。</td>
<td valign="top">すでにある画面を表示して操作します。</td>
<td valign="top">メインモニターは画面を複製し、残りは拡張します。</td>
</tr>
</table>

## インストール

**両方**のコンピューターに同じバージョンをインストールしてください。パッケージはすべて[リリースページ](https://github.com/paell0/pontella/releases/latest)にあります。

**Windows**：`Pontella-<version>-instalador.exe` を実行します。まだ署名されていないため、SmartScreen の警告が表示されます。

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

## 使い方

1. 同じネットワーク上の**両方のコンピューターで Pontella を開きます**。相手が表示されない場合は IP アドレスを入力してください。
2. **ペアリングします。** 両方の画面に同じ 6 桁の数字が表示されていることを確かめ、両方で許可します。
3. **接続します。** どちらのモニターを使うかと表示モードを選び、相手のコンピューターで許可します。
4. **左右の <kbd>Ctrl</kbd> キーで切り替えます。** 同時に押すと、キーボードとマウスの操作先がもう一方のコンピューターに移ります。

## セキュリティとプライバシー

- TLS 1.3 で暗号化。接続できるのはペアリング済みのコンピューターだけです。
- サーバーもアカウントもテレメトリもありません。GitHub に新しいバージョンがあるかを確認するだけで、自動確認はオフにできます。
- 更新は署名されており、自分で選んだときだけインストールされます。

## 知っておきたいこと

- Pontella は現在も開発中です。
- Linux では Wayland（KDE Plasma 6 または GNOME）が必要です。X11 と macOS には対応していません。
- モニターを貸し出すコンピューターは、電源が入っている必要があります。
- Windows のマイクには [VB-CABLE](https://vb-audio.com/Cable/)、Linux のカメラには `v4l2loopback` が必要です。
- 動きの速いゲームには KVM スイッチのほうが向いています。

[GPL-3.0-or-later](../../LICENSE) の自由ソフトウェアです。翻訳の誤りを見つけたら[お知らせください](https://github.com/paell0/pontella/issues)。
