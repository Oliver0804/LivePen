# LivePen 直播畫筆

直播或錄教學時，在螢幕上畫**會自己消失的彩色箭頭和線**，並讓觀眾看到你按了哪些快捷鍵。適合搭配 OBS。有 macOS 版，以及 Windows 預覽版。

![畫圖與按鍵效果（自製背景示意圖）](docs/images/效果-畫圖與按鍵.png)

## 下載

| 系統 | 下載 | 狀態 |
|---|---|---|
| **macOS** 14 以上 | [LivePen-1.0.2-unnotarized.dmg](https://github.com/Oliver0804/LivePen/releases/download/v1.0.2/LivePen-1.0.2-unnotarized.dmg)（[版本頁面與 SHA-256](https://github.com/Oliver0804/LivePen/releases/tag/v1.0.2)） | 預先發行版，未經 Apple 公證，[安裝步驟](#下載與安裝) |
| **Windows** 10 22H2 以上、11（x64） | [LivePen-Windows-1.0.2-x64-preview.zip](https://github.com/Oliver0804/LivePen/releases/download/windows-v1.0.2-preview/LivePen-Windows-1.0.2-x64-preview.zip)（[版本頁面與 SHA-256](https://github.com/Oliver0804/LivePen/releases/tag/windows-v1.0.2-preview)） | **預覽版，未經實機測試**，[使用說明](windows/docs/使用說明.md) |

**下載 Windows 版之前請先看：**

> ⚠️ **這是預覽版，還沒有在實體 Windows 電腦上由人測試過。** 它可能無法正常使用，不建議直接用在正式直播。
>
> - **密碼可能被觀眾看到。** Windows 沒有系統級的密碼輸入保護，LivePen 只能自己判斷，可能漏掉。直播時輸入密碼前，請先按 **Ctrl+Alt+F9** 全部隱藏，或按 **Ctrl+Alt+F7** 關閉鍵盤顯示。
> - **沒有程式碼簽署。** 可能出現 SmartScreen 或防毒警告。被防毒軟體擋下時，**不要執行，也不要關閉防毒**，請回報給我們。
> - **收不到系統管理員身分軟體的按鍵。**
> - **OBS 請用「顯示器擷取」。** 依 OBS 文件判斷，只有這種方式錄得到 LivePen，但還沒有實際測過。
>
> 願意幫忙測試的話，請照[實機確認清單](windows/docs/實機確認清單.md)做一遍（約 10 分鐘），再到 [Issues](https://github.com/Oliver0804/LivePen/issues) 回報。

以下說明以 macOS 版為主，Windows 版請看 [windows/](windows/README.md)。

## 功能

- 箭頭、直線、自由筆跡，7 種顏色，放開後慢慢淡出
- 顯示 ⌘⇧S、Return、方向鍵等按鍵，每按一次顯示一格，由左到右就是按下的順序
- 可以自己加入 App（預設有 KiCad 和 FreeCAD），顯示單一字母快捷鍵，例如 R、M、W
- 沒在畫圖時，滑鼠點擊完全穿透，不搶焦點
- 浮動工具列可以吸附在螢幕邊緣隱藏，或只留常用按鈕
- 閒置時幾乎不用 CPU

## 系統需求（macOS）

macOS 14 以上，Apple 晶片或 Intel。Intel 版只在 Rosetta 下跑過自動測試，**還沒有在 Intel Mac 實機測試**。

## 下載與安裝

這一節是 macOS 版。

[下載 LivePen 1.0.2（預先發行版）](https://github.com/Oliver0804/LivePen/releases/tag/v1.0.2)

> ⚠️ **安裝檔沒有經過 Apple 公證**，Apple 沒有檢查過它，所以第一次打開會被系統擋下。請只從本專案的 GitHub Releases 下載，並核對 SHA-256。不放心的話，可以[自己編譯](#自己編譯)。

1. 打開 `LivePen-1.0.2-unnotarized.dmg`，把 LivePen 拖到「應用程式」。
2. 從「應用程式」打開 LivePen。系統會說無法驗證，先按「完成」，**不要**按「丟到垃圾桶」。
3. 打開「系統設定 › 隱私權與安全性」，往下捲到「安全性」，在 LivePen 的訊息旁按「**仍要打開**」，再確認一次並輸入密碼。這個按鈕只會在剛才被擋下後的一段時間內出現。
4. 之後就能正常打開。

右上角選單列會出現鉛筆圖示，螢幕右側會有浮動工具列。

**更新版本後**，可能要重新允許「輸入監控」，鍵盤顯示才會恢復。清單裡已有 LivePen 但沒有作用時，先按「－」移除，再重新加入。

## 快速上手

| 快捷鍵 | 功能 |
|---|---|
| 按住 ⌃⌥A | 按住時用滑鼠拖曳畫圖，放開就恢復正常 |
| ⌃⌥S | 開關持續畫圖模式，按 Esc 離開 |
| ⌃⌥W / ⌃⌥Q | 切換工具／顏色 |
| ⌃⌥X | 清除全部筆跡 |
| ⌃⌥Z | 開關鍵盤顯示 |
| ⌃⌥B | 開關浮動工具列 |
| ⌃⌥H | 全部隱藏／恢復 |

快捷鍵都能在設定裡更改。完整教學請看[使用說明](docs/使用說明.md)。

## 權限用途

- **畫筆**：不需要任何權限。
- **鍵盤顯示**：需要「輸入監控」，用來知道你按了哪些鍵並顯示在畫面上。不允許也能用畫筆。

## 隱私

- 按鍵只短暫留在記憶體和畫面上，不儲存、不寫入紀錄檔。
- App 在 macOS 沙盒中執行，沒有網路權限，無法連網；只能讀取你在「加入 App」視窗裡自己選的項目。沒有帳號、廣告或使用統計。
- 預設只顯示快捷鍵和功能鍵，一般打字不顯示。用單一字母當指令的軟體可以加進清單，只有它在最前面時才顯示每個按鍵；**清單預設有 KiCad 和 FreeCAD，在裡面打的文字也會顯示**，不需要可以移除。
- 系統偵測到密碼輸入時停止顯示按鍵。但**有些密碼輸入不會通知系統**（例如終端機的 `sudo`、部分網頁或 App），使用「顯示全部按鍵」，或在清單中的 App 裡輸入時，可能被觀眾看到。

## OBS 設定

來源選「macOS 螢幕擷取」，方式選**顯示器擷取**。只擷取單一視窗或單一應用程式時，錄不到 LivePen 的箭頭和按鍵。

## 已知限制

- 一筆只能畫在起點所在的螢幕，不能跨螢幕。
- 畫圖模式的外框、提示和浮動工具列，觀眾也看得到。
- 音量、亮度等媒體鍵不會顯示。
- 無法偵測其他軟體（包括 OBS）自訂的快捷鍵是否重複。
- 選單列太滿時，鉛筆圖示可能被系統隱藏；可從浮動工具列的齒輪，或再打開一次 LivePen 進入設定。
- 介面只有繁體中文。

## 還沒測試的部分

這是預先發行版，以下還沒有驗證：

- 真人實際操作（按住快捷鍵、拖曳、滑鼠靠近工具列、授權後的按鍵顯示、真實密碼欄）
- 用 OBS 實際錄影（只用系統的擷取功能查證過三種擷取方式）
- Intel Mac 實機
- macOS 27 以外的版本

遇到問題歡迎到 Issues 回報，請不要貼上含有密碼或私人內容的截圖。

## English

LivePen is a lightweight menu bar app for macOS, with a Windows preview, for live streaming and screen recording. Draw arrows, lines and freehand strokes that fade away on their own, and show your keyboard shortcuts on screen. Clicks pass through whenever you are not drawing.

- Requires macOS 14 or later, Apple silicon or Intel (Intel is not yet tested on real hardware). The interface is in Traditional Chinese only.
- **The download is not notarized by Apple.** macOS blocks it the first time. Open it once, then go to System Settings › Privacy & Security and click **Open Anyway**. If you prefer, build it from source with `scripts/build-app.sh`.
- This is a pre-release. Hands-on use, recording with OBS, Intel Macs and macOS versions other than 27 have not been tested.
- Hold ⌃⌥A and drag to draw, or press ⌃⌥S to toggle drawing mode and Esc to leave it.
- Drawing needs no permission. Showing keystrokes needs Input Monitoring. By default only shortcuts and function keys are shown; every key is shown while a listed app (KiCad and FreeCAD by default) is frontmost. Keystrokes are never stored, and the sandboxed app has no network access.
- In OBS, use "macOS Screen Capture" with the **Display Capture** method. Window and application capture will not include LivePen.

### Windows preview

- **Not yet tested by a person on a physical Windows PC.** It has only passed automated tests on GitHub Actions virtual machines. It may not work properly, so don't rely on it for a real stream.
- **Passwords may be shown.** Windows has no system-wide secure input signal, so password field detection can miss some fields. Press **Ctrl+Alt+F9** (hide everything) or **Ctrl+Alt+F7** (turn off key display) before typing a password on stream.
- **Not code signed.** SmartScreen or antivirus software may warn you. If your antivirus blocks it, don't run it and don't turn the antivirus off. Please [report it](https://github.com/Oliver0804/LivePen/issues).
- Keys pressed in apps running as administrator are not received. According to the OBS documentation only **Display Capture** will include LivePen; this has not been tested.
- [Download the zip](https://github.com/Oliver0804/LivePen/releases/download/windows-v1.0.2-preview/LivePen-Windows-1.0.2-x64-preview.zip) (Windows 10 22H2 or later, or Windows 11, x64). Hold Ctrl+Alt+F1 and drag to draw.

## 自己編譯

需要 Xcode。目前只用 Xcode 27 編譯過，較舊的版本沒有測試。

```sh
git clone https://github.com/Oliver0804/LivePen.git
cd LivePen
swift test              # 單元測試
scripts/build-app.sh    # 產生 dist/LivePen.app
```

自己編譯的 App 沒有下載標記，可以直接打開。腳本會使用你鑰匙圈裡的簽署憑證；沒有憑證或加上 `ADHOC=1` 時，使用臨時簽署。

測試細節見[測試紀錄](docs/測試紀錄.md)。

## 授權

[MIT](LICENSE) © 2027 BASHCAT
