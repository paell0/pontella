<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>透過自己的網路，使用另一台電腦的螢幕、鍵盤、滑鼠、攝影機和聲音。</b><br>
Windows 和 Linux 可任意搭配。不需要帳號、雲端或線材。

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · **繁體中文**

**[下載](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="一台筆電透過一座橋與另一台電腦的兩台螢幕相連" width="100%">
</picture>

</div>

*Pontella* 在加利西亞語中是「小橋」的意思。你的桌上有一台設備齊全的電腦，旁邊放著筆電。在兩台電腦上開啟 Pontella，筆電就能像直接接上一樣使用那台電腦的螢幕，還有它的鍵盤、滑鼠、網路攝影機、麥克風和喇叭。同時按下左右兩個 <kbd>Ctrl</kbd> 鍵，就能切回原本的電腦。

> [!NOTE]
> 這是精簡版。完整文件請見[英文版](../../README.md)。

## 功能

- **真正的延伸螢幕。** 另一台電腦的螢幕會成為你的螢幕。
- **鍵盤和滑鼠。** 會跟著畫面一起切換，並沿用你自己的鍵盤配置。
- **攝影機、麥克風和喇叭。** 任何應用程式都能使用。攝影機和麥克風只在應用程式使用時才會開啟。
- **共用剪貼簿。** 文字、圖片、檔案和整個資料夾，在一邊複製，在另一邊貼上。
- **保護隱私。** 所有資料都經過加密，直接在兩台電腦之間傳輸。

## 顯示模式

<table>
<tr>
<th width="33%">延伸</th>
<th width="33%">同步</th>
<th width="33%">同步顯示並延伸</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt=""></picture></td>
</tr>
<tr>
<td valign="top">這些螢幕會成為新的顯示器，與原有的並列。</td>
<td valign="top">檢視並控制現有的螢幕。</td>
<td valign="top">主螢幕同步顯示，其餘螢幕用於延伸。</td>
</tr>
</table>

## 安裝

請在**兩台**電腦上安裝相同版本。所有安裝檔都在[發行頁面](https://github.com/paell0/pontella/releases/latest)。

**Windows**：執行 `Pontella-<version>-instalador.exe`。安裝程式尚未簽署，因此 SmartScreen 會顯示警告。

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

## 開始使用

1. 在同一個網路中的**兩台電腦上開啟 Pontella**。如果沒有看到對方，請輸入它的 IP 位址。
2. **配對。** 確認兩邊螢幕顯示的六位數字相同，然後在兩邊都按下接受。
3. **連線。** 選擇要使用哪一方的螢幕和顯示模式，然後在另一台電腦上接受。
4. **用左右 <kbd>Ctrl</kbd> 鍵切換。** 同時按下兩個鍵，就能將鍵盤和滑鼠切換到另一台電腦。

## 安全與隱私

- 使用 TLS 1.3 加密，只有已配對的電腦才能連線。
- 沒有伺服器、帳號或遙測。Pontella 只會向 GitHub 查詢是否有新版本，自動檢查可以關閉。
- 更新經過簽署，只有在你同意時才會安裝。

## 注意事項

- Pontella 仍在開發中。
- Linux 上需要 Wayland（KDE Plasma 6 或 GNOME）。不支援 X11 和 macOS。
- 借出螢幕的電腦必須保持開機。
- Windows 上的麥克風需要 [VB-CABLE](https://vb-audio.com/Cable/)，Linux 上的攝影機需要 `v4l2loopback`。
- 如果要玩快節奏遊戲，KVM 切換器仍是更好的選擇。

自由軟體，採用 [GPL-3.0-or-later](../../LICENSE) 授權。發現翻譯錯誤？[請告訴我們](https://github.com/paell0/pontella/issues)。
