<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>別のコンピューターのモニター、キーボード、マウス、カメラ、音声を、自分のネットワーク経由で使えます。</b><br>
Windows、Linux、macOS を自由に組み合わせられます。アカウントもクラウドもケーブルも不要です。<br>
<a href="https://pontella.app/en/"><b>pontella.app</b></a>

<br>

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · **日本語** · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-%E3%83%8D%E3%82%A4%E3%83%86%E3%82%A3%E3%83%96-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/%E6%9A%97%E5%8F%B7%E5%8C%96-TLS%201.3-0F766E?style=flat-square)
![ライセンス](https://img.shields.io/badge/%E3%83%A9%E3%82%A4%E3%82%BB%E3%83%B3%E3%82%B9-GPL--3.0--or--later-2563EB?style=flat-square)
![状態](https://img.shields.io/badge/%E7%8A%B6%E6%85%8B-%E9%96%8B%E7%99%BA%E4%B8%AD-F59E0B?style=flat-square)

**[ダウンロード](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Mac 版 Pontella：** [Mac ガイド](../macos.md) · [自分でビルド](../building.md#macos)

[機能](#機能) · [表示モード](#表示モード) · [KVM スイッチとの違い](#pontella-か-kvm-スイッチか) · [インストール](#インストール) · [使い方](#使い方) · [セキュリティ](#セキュリティとプライバシー) · [よくある質問](#よくある質問) · [ビルド](../building.md)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="別のコンピューターの 2 台のモニターと橋でつながったノートパソコン。ウィンドウがノートパソコンと 1 台目のモニターで同時に動き、そのまま 2 台目のモニターへ移っていきます" width="100%">
</picture>

</div>

*Pontella* はガリシア語で「小さな橋」という意味です。机には PC、その横にはノートパソコン。両方で Pontella を開くと、ノートパソコンから PC のモニターを直接つないだように使えます。キーボード、マウス、ウェブカメラ、マイク、スピーカーも一緒に使えます。左右の <kbd>Ctrl</kbd> キーを同時に押せば PC に戻ります。

どちら向きにも使え、対応しているどのシステムでも両方の役割をこなせます。

> [!NOTE]
> Pontella は現在も活発に開発中です。実機で検証済みの組み合わせは Windows ↔ Windows、Windows ↔ Arch Linux、macOS ↔ macOS です。Ubuntu は主に仮想マシン上で検証しています。

## 機能

- 🖥️ **本物の追加ディスプレイ。** 相手のモニターがそれぞれ独立した映像ストリームを持つ自分のディスプレイになります。あるいは[今ある画面を複製](#表示モード)することもできます。
- ⌨️ **キーボードとマウス。** 映像と一緒に切り替わります。キー入力は物理的な位置で送られるため、自分のキー配列がそのまま使えます。
- 🎙️ **カメラ、マイク、スピーカー。** カメラとマイクのストリームは必要なときだけ開始されます。各システムで利用できる機能は下の表をご覧ください。
- 📋 **クリップボードを共有。** テキスト、画像、ファイル、フォルダー丸ごとまでサイズを問わず、片方でコピーしてもう片方に貼り付けられます。100 MB を超えるものは確認してから送られ、クリップボード共有はいつでもオフにできます。
- 🔒 **設計段階からプライバシー重視。** データはすべて暗号化され、コンピューター間で直接やり取りされます。自分のネットワークの外には一切出ません。
- 🤝 **ペアリングは一度だけ。** 両方の画面に表示される 6 桁の数字を見比べるだけです。
- ⚡ **使えるときはハードウェア動画処理。** グラフィックカードで H.264 を処理し、使えない場合はプロセッサーに自動で切り替えます。
- 🔁 **途切れてもそのまま再開。** ネットワークが切れても 30 秒間は再接続を試みます。各コンピューターで最後に使ったモードも覚えています。

## 表示モード

接続するたびにいずれかを選びます。

<table>
<tr>
<th width="33%">拡張</th>
<th width="33%">複製</th>
<th width="33%">複製して拡張</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt="借りた 2 台のモニターがどちらも新しいデスクトップを表示しています"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt="モニターにノートパソコンと同じ画面が表示されています"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt="1 台目のモニターにノートパソコンと同じ画面、2 台目に新しいデスクトップが表示されています"></picture></td>
</tr>
<tr>
<td valign="top">借りたモニターが、今あるディスプレイの横に並ぶ新しいディスプレイになります。</td>
<td valign="top">リモートデスクトップのように、コンピューターにすでにある画面を表示して操作します。</td>
<td valign="top">メインモニターは画面を複製し、残りのモニターは画面を拡張します。</td>
</tr>
</table>

## スクリーンショット

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/connect-en-dark.png"><img width="100%" src="../img/connect-en-light.png" alt="机のプレビューを見ながら接続方向と表示モードを選ぶ画面"></picture>
<br><sub>接続する前に机のレイアウトを確認できます</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/session-en-dark.png"><img width="100%" src="../img/session-en-light.png" alt="カメラとマイクが使用中であることを知らせる警告が表示された接続中の画面"></picture>
<br><sub>カメラやマイクがオンになっていると常にひと目でわかります</sub>
<br><br>

</div>

アプリはシステムのライト／ダークテーマに従い、英語、スペイン語、ブラジルポルトガル語、簡体字中国語、繁体字中国語（台湾）、日本語、ドイツ語、フランス語、ロシア語に対応しています。システムの言語が自動で使われ、設定から別の言語を選ぶこともできます。

## 対応状況

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| モニター、キーボード、マウスを貸し出す | ✅ | ✅ | ✅ | ✅ |
| 相手のモニターを新しいディスプレイとして使う | ✅ | ✅ | ✅ | ✅ |
| 複製 | ✅ | ✅ | ✅ | ✅ |
| スピーカー | ✅ | ✅ | ✅ | ✅ |
| 仮想マイク | ✅ ¹ | ✅ | ✅ | — |
| 仮想カメラ | ✅ | ✅ ² | ✅ ² | ビューアーのみ |
| クリップボード | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Windows のマイク：** 別途インストールする無料ドライバー [VB-CABLE](https://vb-audio.com/Cable/) が必要です。</sub><br>
<sub>² **Linux のカメラ：** `v4l2loopback` モジュールが必要です。Ubuntu では `.deb` パッケージが推奨しているため、通常は `apt` で一緒に入ります。Arch では任意パッケージなので、`v4l2loopback-dkms` をインストールしてください。</sub>

Arch Linux（Plasma 6）、Ubuntu 24.04 および 26.04（GNOME）、Windows 11 で開発しています。Linux では Wayland が必要です。Windows 10（1809 以降）は仮想カメラを除き動作するはずですが、未検証です。

## Pontella か KVM スイッチか？

| | KVM スイッチ | Pontella |
|---|:---:|:---:|
| 2 台のコンピューターで 1 組のモニター、キーボード、マウスを共用 | ✅ | ✅ |
| 追加の機器やケーブルが不要 | ❌ | ✅ |
| コンピューター間でのコピー＆ペースト | ❌ | ✅ |
| 無料かつオープンソース | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| 非圧縮映像で遅延の増加なし | ✅ | ❌ |

動きの速いゲームや BIOS 画面の確認には、今でも KVM スイッチのほうが向いています。Pontella は、専用機器を買ったりケーブルを差し替えたりせず、普段の快適なデスクで作業するためのツールです。

## インストール

**両方**のコンピューターに Pontella をインストールしてください。Windows、Ubuntu 24.04 / 26.04、Arch Linux、macOS 向けのパッケージは[最新リリース](https://github.com/paell0/pontella/releases/latest)からダウンロードできます。[すべてのリリース](https://github.com/paell0/pontella/releases)を見るか、[自分でビルド](../building.md#packages)することもできます。両方で同じバージョンを使ってください。

**Windows**：`Pontella-<version>-Windows-x64-installer.exe` を実行します。まだ署名されていないため、SmartScreen の警告が表示されます。

**macOS 14 以降、Apple Silicon / Intel (0.4.0+)：** [DMG](https://github.com/paell0/pontella/releases/latest) をダウンロードするか、[自分でビルド](../macos.md#build-and-test)します。DMG を開き、**Pontella** を **アプリケーション** フォルダへドラッグしてからディスクイメージを排出し、アプリを起動します。信頼できるネットワークでは、ローカルネットワークへのアクセスと着信接続を許可してください。まだ Apple の署名がないため、初回起動は macOS にブロックされます。**システム設定 → プライバシーとセキュリティ** で許可します。

- Mac から別のコンピューターを操作するには **自分のモニターを貸し出す** を選びます。Mac に戻るには **Control + Option + Esc** を押します。
- 別のコンピューターから Mac を操作するには **Mac のアクセス権** を開き、**画面収録を許可** と **アクセシビリティを許可** を選んで Pontella を再起動し、**複製** または **拡張** を選びます。
- Mac のシステム音声は Mac でも再生され、同時に相手のコンピューターへ送られます。相手のカメラはウィンドウで表示され、OBS でキャプチャーできます。

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

接続せずにこのコンピューターで使える機能を確認するには（Linux）：

```bash
pontella --check
```

## 使い方

1. 同じネットワーク上の**両方のコンピューターで Pontella を開きます**。お互いが一覧に表示されます。表示されない場合は IP アドレスを入力してください。
2. **ペアリングします。** 両方の画面に同じ 6 桁の数字が表示されていることを確かめ、両方で許可します。
3. **接続します。** 「相手のモニターを使う」か「自分のモニターを貸し出す」かを選び、表示モードを選択して、相手のコンピューターで許可します。
4. **左右の <kbd>Ctrl</kbd> キーで切り替えます。** 左と右の <kbd>Ctrl</kbd> キーを同時に押すと、キーボードとマウスの操作先がもう一方のコンピューターに移ります。 Mac では左右の <kbd>Ctrl</kbd> キーは Mac に戻るためだけに使われます。もう一方のコンピューターへ戻るには **「…」に切替** を使います。

## 仕組み

```mermaid
flowchart LR
    subgraph L["モニターを貸し出す側"]
        direction TB
        M["モニターとスピーカー"]
        K["キーボードとマウス"]
        C["カメラとマイク"]
    end
    subgraph U["モニターを使う側"]
        direction TB
        D["仮想または複製ディスプレイ"]
        A["アプリ"]
    end
    D == "H.264 映像・音声" ==> M
    K -- "入力" --> A
    C -. "使用中のみ" .-> A
    L <-- "クリップボード" --> U
```

データ量の多いストリームはそれぞれ別の TLS 接続で送られるため、大きなファイルを送ってもマウスの動きが詰まりません。ディスプレイの作成には、Linux では KWin と Mutter を、Windows では [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) を使っています。Mac では画面のキャプチャーに ScreenCaptureKit、H.264 に VideoToolbox を使用します。 詳しくは[プロトコル](../protocol.md)をご覧ください。

## セキュリティとプライバシー

- **双方が証明書を持つ TLS 1.3。** 各コンピューターが自分だけの鍵を生成し、その鍵が外に出ることはありません。
- **なりすましを防ぐペアリング。** 6 桁の数字は両方の証明書から決まります。誰かが通信の間に割り込むと、番号が一致しません。
- **接続できるのはペアリング済みのコンピューターだけ。** 別の設定にしない限り、毎回確認が求められます。
- **操作されている側のコンピューターが優先。** そのコンピューター自身のマウスやキーボードに触れると、相手からは 3 秒間操作できなくなります。モニターだけ残して、相手のマウスやキーボードをワンクリックで無効にすることもできます。
- **カメラとマイクはアプリが使うまでオフ。** 使用中はウィンドウに赤く表示されます。
- **大きなデータがうっかり出ていくことはありません。** 100 MB を超えるデータや 1000 個を超えるファイルは「送信」を押したときだけ送られ、ワンクリックで双方向のクリップボードをオフにできます。
- **パスワードはクリップボード履歴に残りません。** パスワードマネージャーが機密としてマークしている場合に限ります。
- **更新は署名されています。** どこからダウンロードしたものであっても、「更新」を押して署名が有効なときだけ新しいバージョンがインストールされます。
- **サーバーもアカウントもテレメトリもありません。** インターネットに問い合わせるのは GitHub 上に新しいバージョンがあるかどうかだけです（起動時、1 日 1 回、セッション終了時、手動で確認したとき）。あなたの情報は一切送信されず、自動確認は「設定」メニューからオフにできます。

Mac では更新は手動で、Pontella は新しいバージョンを確認しません。

コンピューター同士が見つけ合えるよう、ローカルネットワーク上で名前とシステムを知らせます。Pontella は TCP と UDP のポート **47810** を使います。

## よくある質問

<details>
<summary><b>相手のコンピューターが表示されません</b></summary>

両方が同じネットワークにあり、Pontella を開いている必要があります。Windows ではネットワークを*プライベート*に設定してください。インストーラーはパブリックネットワークのファイアウォールを開けません。Linux では `ufw` が有効ならパッケージが自動で設定します。別のファイアウォールを使っている場合は、TCP と UDP のポート 47810 を開けてください。IP アドレスを入力してペアリングすることもできます。
</details>

<details>
<summary><b>インターネット越しに使えますか？</b></summary>

その用途には設計されていません。Pontella は同じネットワーク内のコンピューターを見つけて接続する仕組みで、中継サーバーはありません。
</details>

<details>
<summary><b>リモートデスクトップやソフトウェア KVM とはどう違いますか？</b></summary>

リモートデスクトップはすでにある画面を映します。ソフトウェア KVM はキーボードとマウスを共有しますが、映像は送りません。Pontella はその両方をこなし、さらに相手のモニターを追加のディスプレイとして使うこともできます。
</details>

<details>
<summary><b>Windows の一部のウィンドウにキーボード入力が届きません</b></summary>

Windows が操作される側の場合、管理者として実行中のウィンドウやロック画面には入力が届きません。
</details>

<details>
<summary><b>X11 や macOS でも動きますか？</b></summary>

Linux では Wayland が必要です。[macOS 版](../macos.md) は Apple Silicon / Intel (0.4.0+) で動作します。権限と設定についてはガイドをご覧ください。
</details>

## ドキュメント

| | |
|---|---|
| [ビルド](../building.md) | コンパイル、パッケージ作成、テスト、コードの構成 |
| [Mac ガイド](../macos.md) | インストール、権限、デバイス、診断 |
| [プロトコル](../protocol.md) | ペアリング、セッション、モード、チャネル |
| [貢献ガイド](../../CONTRIBUTING.md) | 問題の報告や変更の提案 |
| [セキュリティ](../../SECURITY.md) | 脆弱性を非公開で報告する方法 |
| [変更履歴](../../CHANGELOG.md) | 各バージョンの変更点 |

コード、コメント、コミットメッセージは英語です。UI の翻訳は [`app/i18n/`](../../app/i18n) にあります。

## ライセンス

Copyright © 2026 [paell0](https://github.com/paell0)

Pontella は [GNU 一般公衆利用許諾書](../../LICENSE) バージョン 3、または希望に応じてそれ以降のバージョン（`GPL-3.0-or-later`）のもとで提供される自由ソフトウェアです。使用、改変、共有ができ、改変の有無にかかわらず配布する場合は同じライセンスでソースコードを提供する必要があります。無保証で提供されます。Windows インストーラーに含まれるサードパーティ製コンポーネントには[それぞれのライセンス](../../app/installers/licenses/THIRD-PARTY.txt)が適用されます。

## 謝辞

Mac パッケージには[これらのサードパーティー製コンポーネントとライセンス](../../app/macos/THIRD-PARTY.txt)が含まれています。

Pontella は [Qt](https://www.qt.io/)、[FFmpeg](https://ffmpeg.org/)、[OpenSSL](https://www.openssl.org/)、[PipeWire](https://pipewire.org/)、[KPipeWire](https://invent.kde.org/plasma/kpipewire)、[v4l2loopback](https://github.com/v4l2loopback/v4l2loopback)、[Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) の上に成り立っています。

翻訳の誤りを見つけたら[お知らせください](https://github.com/paell0/pontella/issues)。
