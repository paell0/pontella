<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>透過自己的網路，使用另一台電腦的螢幕、鍵盤、滑鼠、攝影機和聲音。</b><br>
Windows、Linux 和 macOS 可任意搭配。不需要帳號、雲端或線材。<br>
<a href="https://pontella.app/en/"><b>pontella.app</b></a>

<br>

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · **繁體中文**

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-%E5%8E%9F%E7%94%9F-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/%E5%8A%A0%E5%AF%86-TLS%201.3-0F766E?style=flat-square)
![授權條款](https://img.shields.io/badge/%E6%8E%88%E6%AC%8A%E6%A2%9D%E6%AC%BE-GPL--3.0--or--later-2563EB?style=flat-square)
![狀態](https://img.shields.io/badge/%E7%8B%80%E6%85%8B-%E9%96%8B%E7%99%BC%E4%B8%AD-F59E0B?style=flat-square)

**[下載](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Pontella Mac 版：** [Mac 指南](../macos.md) · [自行建置](../building.md#macos)

[功能](#功能) · [顯示模式](#顯示模式) · [還是 KVM 切換器？](#pontella-還是-kvm-切換器) · [安裝](#安裝) · [開始使用](#開始使用) · [安全與隱私](#安全與隱私) · [常見問題](#常見問題) · [自行建置](../building.md)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="一台筆電透過一座橋與另一台電腦的兩台螢幕相連。一個視窗同時在筆電和第一台螢幕上移動，接著跨越到第二台螢幕" width="100%">
</picture>

</div>

*Pontella* 在加利西亞語中是「小橋」的意思。你的桌上有一台設備齊全的電腦，旁邊放著筆電。在兩台電腦上開啟 Pontella，筆電就能像直接接上一樣使用那台電腦的螢幕，還有它的鍵盤、滑鼠、網路攝影機、麥克風和喇叭。同時按下左右兩個 <kbd>Ctrl</kbd> 鍵，就能切回原本的電腦。

它支援雙向運作，任何受支援的系統都能擔任其中任一角色。

> [!NOTE]
> Pontella 仍在積極開發中。已在實體硬體上測試：Windows ↔ Windows、Windows ↔ Arch Linux 與 macOS ↔ macOS。Ubuntu 目前主要在虛擬機器中測試。

## 功能

- 🖥️ **真正的延伸螢幕。** 另一台電腦的螢幕會成為你的螢幕，每台都有獨立的視訊串流；也可以[同步顯示原有的螢幕](#顯示模式)。
- ⌨️ **鍵盤和滑鼠。** 會跟著畫面一起切換。按鍵會依實體鍵位傳送，因此會沿用你自己的鍵盤配置。
- 🎙️ **攝影機、麥克風和揚聲器。** 攝影機和麥克風依需求啟動。下表列出各系統支援的功能。
- 📋 **共用剪貼簿。** 不限大小的文字、圖片、檔案和整個資料夾，在一邊複製，在另一邊貼上。超過 100 MB 的內容會等你確認後才傳送，你也可以隨時關閉剪貼簿。
- 🔒 **從設計就注重隱私。** 所有資料都經過加密，直接在兩台電腦之間傳輸，不會離開你的網路。
- 🤝 **配對一次即可。** 核對兩台螢幕上的六位數字，就這麼簡單。
- ⚡ **優先使用硬體視訊處理。** 透過顯示卡處理 H.264，不支援時則自動改由處理器處理。
- 🔁 **斷線後自動銜接。** 若網路中斷，Pontella 會持續重試 30 秒，並記住與每台電腦上次使用的模式。

## 顯示模式

每次連線時都可以選擇一種模式。

<table>
<tr>
<th width="33%">延伸</th>
<th width="33%">同步顯示</th>
<th width="33%">同步顯示並延伸</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt="兩台借來的螢幕都顯示新的桌面"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt="螢幕顯示與筆電相同的畫面"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt="第一台螢幕顯示與筆電相同的畫面，第二台顯示新的桌面"></picture></td>
</tr>
<tr>
<td valign="top">借來的螢幕會成為新的顯示器，與電腦原有的螢幕並列。</td>
<td valign="top">就像遠端桌面一樣，檢視並控制電腦原本的螢幕。</td>
<td valign="top">主螢幕同步顯示，其餘螢幕用於延伸。</td>
</tr>
</table>

## 畫面截圖

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/connect-en-dark.png"><img width="100%" src="../img/connect-en-light.png" alt="選擇連線方向與顯示模式，並附有桌面配置預覽"></picture>
<br><sub>連線前就能先預覽你的桌面配置</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/session-en-dark.png"><img width="100%" src="../img/session-en-light.png" alt="連線進行中的畫面，顯示攝影機與麥克風正在使用中的警示"></picture>
<br><sub>隨時都能清楚知道攝影機或麥克風是否已開啟</sub>
<br><br>

</div>

應用程式會跟隨系統的淺色或深色主題，並支援英文、西班牙文、巴西葡萄牙文、簡體中文、繁體中文（台灣）、日文、德文、法文和俄文。程式預設使用系統語言，你也可以在「設定」中改選其他語言。

## 平台支援

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| 借出螢幕、鍵盤和滑鼠 | ✅ | ✅ | ✅ | ✅ |
| 把另一台電腦的螢幕當作新螢幕使用 | ✅ | ✅ | ✅ | ✅ |
| 同步顯示 | ✅ | ✅ | ✅ | ✅ |
| 喇叭 | ✅ | ✅ | ✅ | ✅ |
| 虛擬麥克風 | ✅ ¹ | ✅ | ✅ | — |
| 虛擬攝影機 | ✅ | ✅ ² | ✅ ² | 僅檢視視窗 |
| 剪貼簿 | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Windows 上的麥克風：** 需要另外安裝免費驅動程式 [VB-CABLE](https://vb-audio.com/Cable/)。</sub><br>
<sub>² **Linux 上的攝影機：** 需要 `v4l2loopback` 模組。在 Ubuntu 上，`.deb` 套件將它列為建議相依項目，因此 `apt` 通常會一併安裝。在 Arch 上為選用項目，請安裝 `v4l2loopback-dkms`。</sub>

在搭載 Plasma 6 的 Arch Linux、搭載 GNOME 的 Ubuntu 24.04 與 26.04，以及 Windows 11 上開發。Linux 上需要 Wayland。Windows 10（1809 或更新版本）除了虛擬攝影機外應該可以運作，但尚未經過測試。

## Pontella 還是 KVM 切換器？

| | KVM 切換器 | Pontella |
|---|:---:|:---:|
| 兩台電腦共用一組螢幕、鍵盤和滑鼠 | ✅ | ✅ |
| 不需要額外硬體或線材 | ❌ | ✅ |
| 在電腦之間複製貼上 | ❌ | ✅ |
| 免費且開源 | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| 無壓縮畫面、沒有額外延遲 | ✅ | ❌ |

如果要玩快節奏遊戲，或需要看 BIOS 畫面，KVM 切換器仍是更好的選擇。Pontella 是為了讓你不用額外買設備、也不用拔插線材，就能在舒適的書桌上工作。

## 安裝

請在**兩台**電腦上都安裝 Pontella。你可以從[最新發行頁面](https://github.com/paell0/pontella/releases/latest)下載 Windows、Ubuntu 24.04 / 26.04、Arch Linux 與 macOS 的安裝檔，瀏覽[所有發行版本](https://github.com/paell0/pontella/releases)，或[自行建置](../building.md#packages)。兩台電腦請使用相同版本。

**Windows**：執行 `Pontella-<version>-Windows-x64-installer.exe`。安裝程式尚未簽署，因此 SmartScreen 會顯示警告。

**macOS 14 以上，Apple Silicon / Intel (0.4.0+)：** 請下載 [DMG](https://github.com/paell0/pontella/releases/latest)，或[自行建置](../macos.md#build-and-test)。開啟後，將 **Pontella** 拖入 **應用程式**，退出磁碟映像並開啟應用程式。請在受信任的網路上允許存取本機網路和傳入連線。應用程式尚未經過 Apple 簽署，macOS 會封鎖首次開啟，請在 **系統設定 → 隱私權與安全性** 中允許開啟。

- 要從 Mac 控制另一台電腦，請選擇 **借出我的螢幕**，按 **Control + Option + Esc** 返回 Mac。
- 要從另一台電腦控制 Mac，請開啟 **Mac 權限**，點擊 **允許螢幕錄製** 和 **允許輔助使用**，重新開啟 Pontella，然後選擇 **同步顯示** 或 **延伸**。
- Mac 會在本機播放系統聲音，同時傳送到另一台電腦。遠端攝影機在視窗中顯示，可在 OBS 中擷取。

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

若想在不連線到任何電腦的情況下，查看這台電腦支援哪些功能（Linux）：

```bash
pontella --check
```

## 開始使用

1. 在同一個網路中的**兩台電腦上開啟 Pontella**。兩台會出現在彼此的清單中；如果沒有看到對方，請輸入它的 IP 位址。
2. **配對。** 確認兩邊螢幕顯示的六位數字相同，然後在兩邊都按下接受。
3. **連線。** 選擇「使用對方的螢幕」或「借出我的螢幕」，挑選一個顯示模式，然後在另一台電腦上接受。
4. **用左右 <kbd>Ctrl</kbd> 鍵切換。** 同時按下左右兩個 <kbd>Ctrl</kbd> 鍵，就能在兩台電腦之間切換鍵盤和滑鼠。 在 Mac 上，左右 <kbd>Ctrl</kbd> 鍵只用於返回 Mac；要回到另一台電腦，請使用 **切換到「…」**。

## 運作原理

```mermaid
flowchart LR
    subgraph L["借出螢幕的一方"]
        direction TB
        M["螢幕和喇叭"]
        K["鍵盤和滑鼠"]
        C["攝影機和麥克風"]
    end
    subgraph U["使用螢幕的一方"]
        direction TB
        D["虛擬或同步螢幕"]
        A["你的應用程式"]
    end
    D == "H.264 視訊、音訊" ==> M
    K -- "輸入" --> A
    C -. "僅在使用時" .-> A
    L <-- "剪貼簿" --> U
```

每個高流量串流都有獨立的 TLS 連線，因此傳送大型檔案不會拖慢滑鼠。螢幕在 Linux 上由 KWin 與 Mutter 建立，在 Windows 上則使用 [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver)。Mac 使用 ScreenCaptureKit 擷取畫面，並使用 VideoToolbox 進行 H.264 編碼。 詳細內容請見[通訊協定](../protocol.md)。

## 安全與隱私

- **雙方各自擁有憑證的 TLS 1.3。** 每台電腦都會產生自己的金鑰，金鑰永遠不會離開那台電腦。
- **配對可防範冒充。** 六位數字取決於雙方的憑證；只要有人從中攔截，代碼就會不相符。
- **只有已配對的電腦才能連線**，而且除非你另外設定，否則每次都會詢問確認。
- **被控制的電腦優先。** 一旦你動到它自己的滑鼠或鍵盤，另一台電腦在 3 秒內都無法操作任何東西。你也可以按一下停用對方的滑鼠或鍵盤，只繼續使用螢幕。
- **攝影機和麥克風預設關閉**，直到有應用程式使用時才開啟，視窗會以紅色標示提醒。
- **不會誤傳龐大檔案。** 超過 100 MB 或 1000 個檔案只有在你按下「傳送」時才會送出，按一下就能雙向關閉剪貼簿。
- **密碼不會留在剪貼簿歷史紀錄中**，只要你的密碼管理員將其標記為機密。
- **更新皆經過簽署。** 無論從哪裡下載，Pontella 只會在你按下「更新」且簽章有效時才會安裝新版本。
- **沒有伺服器、帳號或遙測。** 它唯一會連上網做的事，就是向 GitHub 確認有沒有新版本（開啟時、每天一次、連線結束時，以及你手動檢查時）。它不會傳送任何關於你的資料，自動檢查也可以在「設定」選單中關閉。

在 Mac 上，更新需要手動進行，Pontella 不會檢查新版本。

電腦會在區域網路上廣播自己的名稱與系統，好讓彼此找到對方。Pontella 使用 **47810** 連接埠（TCP 與 UDP）。

## 常見問題

<details>
<summary><b>沒有看到另一台電腦</b></summary>

兩台電腦必須在同一個網路中，並且都已開啟 Pontella。在 Windows 上，網路必須設為*私人*：安裝程式不會在公用網路上開啟防火牆。在 Linux 上，如果 `ufw` 正在運作，套件會自動設定；如果使用其他防火牆，請開啟 TCP 與 UDP 的 47810 連接埠。你也可以輸入 IP 位址來配對。
</details>

<details>
<summary><b>可以透過網際網路使用嗎？</b></summary>

這不是它的設計用途。Pontella 用來在同一個網路中尋找並連線電腦，沒有中繼伺服器。
</details>

<details>
<summary><b>這和遠端桌面或軟體 KVM 有什麼不同？</b></summary>

遠端桌面只會顯示原本就存在的畫面；軟體 KVM 只分享鍵盤和滑鼠，不傳送畫面。Pontella 兩者都能做到，還能把另一台電腦的螢幕變成額外的延伸螢幕。
</details>

<details>
<summary><b>鍵盤輸入無法傳送到某些 Windows 視窗</b></summary>

當被控制的是 Windows 電腦時，輸入無法傳送到以系統管理員身分執行的視窗或鎖定畫面。
</details>

<details>
<summary><b>支援 X11 或 macOS 嗎？</b></summary>

Linux 上需要 Wayland。[macOS 版](../macos.md) 可在 Apple Silicon / Intel (0.4.0+) 上執行。權限與設定說明請見指南。
</details>

## 文件

| | |
|---|---|
| [建置指南](../building.md) | 編譯、打包、測試與程式碼導覽 |
| [Mac 指南](../macos.md) | 安裝、權限、裝置與診斷 |
| [通訊協定](../protocol.md) | 配對、連線工作階段、模式與通道 |
| [參與貢獻](../../CONTRIBUTING.md) | 回報問題或提出修改建議 |
| [安全性](../../SECURITY.md) | 私下回報安全性漏洞 |
| [變更紀錄](../../CHANGELOG.md) | 每個版本的變更內容 |

程式碼、註解與提交訊息均為英文。介面翻譯位於 [`app/i18n/`](../../app/i18n)。

## 授權條款

Copyright © 2026 [paell0](https://github.com/paell0)

Pontella 是自由軟體，採用 [GNU 通用公眾授權條款](../../LICENSE)第 3 版或（依你選擇的）任何更新版本（`GPL-3.0-or-later`）。你可以自由使用、修改與分享；若你要散布本軟體（無論是否修改），都必須以相同的授權條款提供原始碼。本軟體不提供任何擔保。Windows 安裝程式中的第三方元件各自保留[原本的授權條款](../../app/installers/licenses/THIRD-PARTY.txt)。

## 致謝

Mac 套件包含[這些第三方元件及其授權](../../app/macos/THIRD-PARTY.txt)。

Pontella 建構於 [Qt](https://www.qt.io/)、[FFmpeg](https://ffmpeg.org/)、[OpenSSL](https://www.openssl.org/)、[PipeWire](https://pipewire.org/)、[KPipeWire](https://invent.kde.org/plasma/kpipewire)、[v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) 與 [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) 之上。

發現翻譯錯誤？[請告訴我們](https://github.com/paell0/pontella/issues)。
