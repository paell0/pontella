<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>通过自己的网络，使用另一台电脑的显示器、键盘、鼠标、摄像头和声音。</b><br>
Windows 和 Linux 可任意组合。无需账号，无需云服务，无需线缆。

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · **简体中文** · [繁體中文](README.zh-TW.md)

**[下载](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="一台笔记本电脑通过一座桥与另一台电脑的两台显示器相连" width="100%">
</picture>

</div>

*Pontella* 在加利西亚语中意为“小桥”。你的桌上有一台配置齐全的电脑，旁边放着笔记本。在两台电脑上打开 Pontella，笔记本就能像直接连接一样使用那台电脑的显示器，还有它的键盘、鼠标、摄像头、麦克风和扬声器。同时按下左右两个 <kbd>Ctrl</kbd> 键，即可切回原来的电脑。

> [!NOTE]
> 这是精简版。完整文档请看[英文版](../../README.md)。

## 功能

- **真正的扩展屏幕。** 另一台电脑的显示器会成为你的显示器。
- **键盘和鼠标。** 随画面一起切换，并沿用你自己的键盘布局。
- **摄像头、麦克风和扬声器。** 任何应用都能使用。摄像头和麦克风只在应用使用时才会开启。
- **共用剪贴板。** 文本、图片、文件和整个文件夹，在一边复制，在另一边粘贴。
- **保护隐私。** 所有数据都经过加密，在两台电脑之间直接传输。

## 显示模式

<table>
<tr>
<th width="33%">扩展</th>
<th width="33%">镜像</th>
<th width="33%">镜像并扩展</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt=""></picture></td>
</tr>
<tr>
<td valign="top">这些显示器会成为新的屏幕，与原有屏幕并列。</td>
<td valign="top">查看并控制已有的屏幕。</td>
<td valign="top">主显示器镜像屏幕，其余显示器用于扩展。</td>
</tr>
</table>

## 安装

请在**两台**电脑上安装相同版本。所有安装包都在[发布页面](https://github.com/paell0/pontella/releases/latest)。

**Windows**：运行 `Pontella-<version>-instalador.exe`。安装程序尚未签名，因此 SmartScreen 会发出警告。

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

## 快速上手

1. 在同一网络中的**两台电脑上打开 Pontella**。如果没有看到对方，请输入它的 IP 地址。
2. **配对。** 确认两边屏幕显示的六位数字相同，然后在两边都点击接受。
3. **连接。** 选择使用哪一方的显示器和显示模式，然后在另一台电脑上接受。
4. **用左右 <kbd>Ctrl</kbd> 键切换。** 同时按下两个键，即可将键盘和鼠标切换到另一台电脑。

## 安全与隐私

- 使用 TLS 1.3 加密，只有已配对的电脑才能连接。
- 没有服务器、账号或遥测。Pontella 只会向 GitHub 查询是否有新版本，自动检查可以关闭。
- 更新经过签名，只有在你同意时才会安装。

## 须知

- Pontella 仍在开发中。
- Linux 上需要 Wayland（KDE Plasma 6 或 GNOME）。不支持 X11 和 macOS。
- 借出显示器的电脑必须处于开机状态。
- Windows 上的麦克风需要 [VB-CABLE](https://vb-audio.com/Cable/)，Linux 上的摄像头需要 `v4l2loopback`。
- 如果要玩快节奏游戏，KVM 切换器仍是更好的选择。

自由软件，采用 [GPL-3.0-or-later](../../LICENSE) 许可证。发现翻译错误？[请告诉我们](https://github.com/paell0/pontella/issues)。
