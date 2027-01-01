<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>通过自己的网络，使用另一台电脑的显示器、键盘、鼠标、摄像头和声音。</b><br>
Windows、Linux 和 macOS 可任意组合。无需账号，无需云服务，无需线缆。<br>
<a href="https://pontella.app/en/"><b>pontella.app</b></a>

<br>

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · **简体中文** · [繁體中文](README.zh-TW.md)

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-%E5%8E%9F%E7%94%9F-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/%E5%8A%A0%E5%AF%86-TLS%201.3-0F766E?style=flat-square)
![许可证](https://img.shields.io/badge/%E8%AE%B8%E5%8F%AF%E8%AF%81-GPL--3.0--or--later-2563EB?style=flat-square)
![状态](https://img.shields.io/badge/%E7%8A%B6%E6%80%81-%E5%BC%80%E5%8F%91%E4%B8%AD-F59E0B?style=flat-square)

**[下载](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Pontella Mac 版：** [Mac 指南](../macos.md) · [自行构建](../building.md#macos)

[功能](#功能) · [显示模式](#显示模式) · [还是 KVM 切换器？](#pontella-还是-kvm-切换器) · [安装](#安装) · [快速上手](#快速上手) · [安全与隐私](#安全与隐私) · [常见问题](#常见问题) · [自行编译](../building.md)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="一台笔记本电脑通过一座桥与另一台电脑的两台显示器相连。一个窗口在笔记本电脑和第一台显示器上同步移动，随后跨越到第二台显示器" width="100%">
</picture>

</div>

*Pontella* 在加利西亚语中意为“小桥”。你的桌上有一台配置齐全的电脑，旁边放着笔记本。在两台电脑上打开 Pontella，笔记本就能像直接连接一样使用那台电脑的显示器，还有它的键盘、鼠标、摄像头、麦克风和扬声器。同时按下左右两个 <kbd>Ctrl</kbd> 键，即可切回原来的电脑。

它可以双向使用，任何受支持的系统都可以担任任意一方。

> [!NOTE]
> Pontella 仍在积极开发中。已在实体硬件上测试：Windows ↔ Windows、Windows ↔ Arch Linux 和 macOS ↔ macOS。Ubuntu 目前主要在虚拟机中测试。

## 功能

- 🖥️ **真正的扩展屏幕。** 另一台电脑的显示器会成为你的显示器，每台都有独立的视频流；你也可以[镜像现有屏幕](#显示模式)。
- ⌨️ **键盘和鼠标。** 随画面一起切换。按键按物理位置传输，因此仍沿用你自己的键盘布局。
- 🎙️ **摄像头、麦克风和扬声器。** 摄像头和麦克风按需启动。下表列出了各系统支持的功能。
- 📋 **共用剪贴板。** 支持任意大小的文本、图片、文件和整个文件夹。在一边复制，在另一边粘贴。超过 100 MB 的内容会等待你确认后再发送，你也可以随时关闭剪贴板。
- 🔒 **原生隐私保护。** 所有数据都经过加密，在两台电脑之间直接传输，不会离开你的网络。
- 🤝 **配对一次即可。** 核对两台电脑屏幕上的六位数字，仅此而已。
- ⚡ **支持硬件视频编解码。** 优先使用显卡处理 H.264，不可用时自动回退到处理器。
- 🔁 **断线自动续接。** 如果网络中断，Pontella 会在 30 秒内持续重试，并记住每台电脑上次使用的模式。

## 显示模式

每次连接时都可以选择一种模式。

<table>
<tr>
<th width="33%">扩展</th>
<th width="33%">镜像</th>
<th width="33%">镜像并扩展</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt="两台借来的显示器都显示新的桌面"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt="显示器显示与笔记本电脑相同的画面"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt="第一台显示器显示与笔记本电脑相同的画面，第二台显示新的桌面"></picture></td>
</tr>
<tr>
<td valign="top">借用的显示器会成为新的屏幕，与电脑原有屏幕并列。</td>
<td valign="top">像远程桌面一样，查看并控制电脑已有的屏幕。</td>
<td valign="top">主显示器镜像屏幕，其余显示器用于扩展。</td>
</tr>
</table>

## 界面截图

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/connect-en-dark.png"><img width="100%" src="../img/connect-en-light.png" alt="选择连接方向和显示模式，并附带桌面布局预览"></picture>
<br><sub>连接前即可预览你的桌面布局</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/session-en-dark.png"><img width="100%" src="../img/session-en-light.png" alt="进行中的会话界面，带有摄像头和麦克风正在使用的提示"></picture>
<br><sub>随时清楚摄像头或麦克风是否处于开启状态</sub>
<br><br>

</div>

应用会跟随系统的浅色或深色主题，支持英语、西班牙语、巴西葡萄牙语、简体中文、繁体中文（台湾）、日语、德语、法语和俄语。它默认使用系统语言，你也可以在“设置”中切换为其他语言。

## 平台支持

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| 借出显示器、键盘和鼠标 | ✅ | ✅ | ✅ | ✅ |
| 将另一台电脑的显示器用作新屏幕 | ✅ | ✅ | ✅ | ✅ |
| 镜像 | ✅ | ✅ | ✅ | ✅ |
| 扬声器 | ✅ | ✅ | ✅ | ✅ |
| 虚拟麦克风 | ✅ ¹ | ✅ | ✅ | — |
| 虚拟摄像头 | ✅ | ✅ ² | ✅ ² | 仅查看窗口 |
| 剪贴板 | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Windows 上的麦克风：** 需要单独安装免费驱动 [VB-CABLE](https://vb-audio.com/Cable/)。</sub><br>
<sub>² **Linux 上的摄像头：** 需要 `v4l2loopback` 模块。在 Ubuntu 上，`.deb` 包将其列为推荐依赖，`apt` 通常会一并安装。在 Arch 上为可选依赖，请安装 `v4l2loopback-dkms`。</sub>

在配备 Plasma 6 的 Arch Linux、配备 GNOME 的 Ubuntu 24.04 / 26.04 以及 Windows 11 上开发。Linux 上需要 Wayland。Windows 10（1809 及以上）除虚拟摄像头外应当可以运行，但尚未测试。

## Pontella 还是 KVM 切换器？

| | KVM 切换器 | Pontella |
|---|:---:|:---:|
| 两台电脑共用一套显示器、键盘和鼠标 | ✅ | ✅ |
| 无需额外硬件或线缆 | ❌ | ✅ |
| 电脑之间复制粘贴 | ❌ | ✅ |
| 免费且开源 | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| 无压缩画面、无额外延迟 | ✅ | ❌ |

如果要玩快节奏游戏，或需要查看 BIOS，KVM 切换器仍是更好的选择。Pontella 适合在舒适的桌面上办公，不必额外购买设备，也不用拔插线缆。

## 安装

请在**两台**电脑上都安装 Pontella。你可以从[最新发布页面](https://github.com/paell0/pontella/releases/latest)下载 Windows、Ubuntu 24.04 / 26.04、Arch Linux 和 macOS 的安装包，查看[所有发布版本](https://github.com/paell0/pontella/releases)，或[自行编译](../building.md#packages)。两台电脑请使用相同版本。

**Windows**：运行 `Pontella-<version>-Windows-x64-installer.exe`。安装程序尚未签名，因此 SmartScreen 会发出警告。

**macOS 14 及以上，Apple Silicon / Intel (0.4.0+)：** 请下载 [DMG](https://github.com/paell0/pontella/releases/latest)，或[自行构建](../macos.md#build-and-test)。打开后，将 **Pontella** 拖入 **应用程序**，推出磁盘映像并打开应用。请在可信网络中允许访问本地网络和接受传入连接。应用尚未经过 Apple 签名，macOS 会阻止首次打开，请在 **系统设置 → 隐私与安全性** 中允许打开。

- 要从 Mac 控制另一台电脑，请选择 **借出我的显示器**，按 **Control + Option + Esc** 返回 Mac。
- 要从另一台电脑控制 Mac，请打开 **Mac 权限**，点击 **允许屏幕录制** 和 **允许辅助功能**，重新打开 Pontella，然后选择 **镜像** 或 **扩展**。
- Mac 会在本地播放系统声音，同时将其发送到另一台电脑。远程摄像头在窗口中显示，可在 OBS 中捕获。

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

若想在不连接任何设备的情况下检查电脑支持哪些功能（Linux）：

```bash
pontella --check
```

## 快速上手

1. 在同一网络中的**两台电脑上打开 Pontella**。双方会出现在彼此的列表中；如果没有看到对方，请输入它的 IP 地址。
2. **配对。** 确认两边屏幕显示的六位数字相同，然后在两边都点击接受。
3. **连接。** 选择“使用对方的显示器”或“借出我的显示器”，挑选一个显示模式，然后在另一台电脑上接受。
4. **用左右 <kbd>Ctrl</kbd> 键切换。** 同时按下左、右 <kbd>Ctrl</kbd> 键，即可在两台电脑之间切换键盘和鼠标。 在 Mac 上，左右 <kbd>Ctrl</kbd> 键只用于返回 Mac；要回到另一台电脑，请使用 **切换到“…”**。

## 工作原理

```mermaid
flowchart LR
    subgraph L["借出显示器的一方"]
        direction TB
        M["显示器和扬声器"]
        K["键盘和鼠标"]
        C["摄像头和麦克风"]
    end
    subgraph U["使用显示器的一方"]
        direction TB
        D["虚拟或镜像屏幕"]
        A["你的应用"]
    end
    D == "H.264 视频、音频" ==> M
    K -- "输入" --> A
    C -. "仅在使用时" .-> A
    L <-- "剪贴板" --> U
```

每个大流量通道都有独立的 TLS 连接，因此传输大文件不会卡住鼠标。屏幕在 Linux 上通过 KWin 和 Mutter 创建，在 Windows 上通过 [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) 创建。Mac 使用 ScreenCaptureKit 捕获屏幕，并使用 VideoToolbox 进行 H.264 编码。 更多细节见[协议说明](../protocol.md)。

## 安全与隐私

- **双方均持有证书的 TLS 1.3。** 每台电脑都会生成自己的密钥，密钥永远不会离开本机。
- **配对可防冒充。** 六位数字由双方的证书共同决定；如果有人在中间拦截，数字将无法匹配。
- **只有已配对的电脑才能连接**，而且除非你另有设置，否则每次都会询问确认。
- **被控制的电脑优先。** 一旦你操作了它自己的鼠标或键盘，另一台电脑在 3 秒内无法进行任何操作。你也可以一键禁用对方的鼠标或键盘，仅保留显示器。
- **摄像头和麦克风默认关闭**，直到有应用使用时才开启，窗口会以红色标出提示。
- **不会误传大文件。** 超过 100 MB 或 1000 个文件只有在你点击“发送”后才会传出，一键即可双向关闭剪贴板。
- **密码不会留在剪贴板历史中**，只要你的密码管理器将其标记为机密内容。
- **更新均经过签名。** 无论安装包从何处下载，Pontella 只会在你点击“更新”且签名校验有效时才安装新版本。
- **没有服务器、账号或遥测。** 它唯一访问互联网的操作就是向 GitHub 查询是否有新版本（启动时、每天一次、会话结束时以及你手动检查时）。不会发送任何关于你的信息，自动检查也可以在“设置”菜单中关闭。

在 Mac 上，更新需要手动进行，Pontella 不会检查新版本。

电脑会在局域网内广播自己的名称和系统以便彼此发现。Pontella 使用 **47810** 端口（TCP 和 UDP）。

## 常见问题

<details>
<summary><b>看不到另一台电脑</b></summary>

两台电脑必须在同一网络下，且都已打开 Pontella。在 Windows 上，网络必须设为*专用*：安装程序不会在公用网络上放行防火墙。在 Linux 上，如果启用了 `ufw`，安装包会自动配置；如果使用其他防火墙，请放行 TCP 和 UDP 的 47810 端口。你也可以输入 IP 地址来配对。
</details>

<details>
<summary><b>可以通过互联网使用吗？</b></summary>

它并非为此设计。Pontella 用于在同一局域网内发现并连接电脑，没有中继服务器。
</details>

<details>
<summary><b>它与远程桌面或软件 KVM 有什么区别？</b></summary>

远程桌面只显示已有的屏幕；软件 KVM 只共享键盘和鼠标，不传输画面。Pontella 兼顾两者，还能把另一台电脑的显示器变成额外的扩展屏幕。
</details>

<details>
<summary><b>键盘输入无法作用于部分 Windows 窗口</b></summary>

当 Windows 作为被控制的一方时，输入无法到达以管理员身份运行的窗口或锁屏界面。
</details>

<details>
<summary><b>支持 X11 或 macOS 吗？</b></summary>

Linux 上需要 Wayland。[macOS 版](../macos.md) 可在 Apple Silicon / Intel (0.4.0+) 上运行。权限和设置说明见指南。
</details>

## 文档

| | |
|---|---|
| [编译构建](../building.md) | 编译、打包、测试以及代码结构导览 |
| [Mac 指南](../macos.md) | 安装、权限、设备与诊断 |
| [协议说明](../protocol.md) | 配对、会话、模式与通道 |
| [参与贡献](../../CONTRIBUTING.md) | 报告问题或提交修改建议 |
| [安全策略](../../SECURITY.md) | 私下报告安全漏洞 |
| [更新日志](../../CHANGELOG.md) | 每个版本的变动内容 |

代码、注释和提交信息均使用英语。界面翻译位于 [`app/i18n/`](../../app/i18n)。

## 许可证

Copyright © 2026 [paell0](https://github.com/paell0)

Pontella 是自由软件，依据 [GNU 通用公共许可证](../../LICENSE)第 3 版或（由你选择的）任何更高版本（`GPL-3.0-or-later`）发布。你可以自由使用、修改和分享；如果你分发本软件（无论是否修改），都必须在同一许可证下提供源代码。本软件不提供任何担保。Windows 安装程序中的第三方组件仍沿用[各自的许可证](../../app/installers/licenses/THIRD-PARTY.txt)。

## 致谢

Mac 软件包包含[这些第三方组件及其许可证](../../app/macos/THIRD-PARTY.txt)。

Pontella 基于 [Qt](https://www.qt.io/)、[FFmpeg](https://ffmpeg.org/)、[OpenSSL](https://www.openssl.org/)、[PipeWire](https://pipewire.org/)、[KPipeWire](https://invent.kde.org/plasma/kpipewire)、[v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) 和 [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) 构建。

发现翻译错误？[请告诉我们](https://github.com/paell0/pontella/issues)。
