# LivePen Windows 1.0.2 預覽版

> ⚠️ **這是預覽版，還沒有在實體 Windows 電腦上由人測試過。** 它可能無法正常使用，不建議直接用在正式直播。
>
> - **密碼可能被觀眾看到。** Windows 沒有系統級的密碼輸入保護，LivePen 只能自己判斷，可能漏掉。直播時輸入密碼前，請先按 **Ctrl+Alt+F9** 全部隱藏，或按 **Ctrl+Alt+F7** 關閉鍵盤顯示。
> - **沒有程式碼簽署。** 可能出現 SmartScreen 或防毒警告。被防毒軟體擋下時，**不要執行，也不要關閉防毒**，請回報給我們。
> - **收不到系統管理員身分軟體的按鍵。**
> - **OBS 請用「顯示器擷取」。** 依 OBS 文件判斷，只有這種方式錄得到 LivePen，但還沒有實際測過。

在 Windows 上直播或錄教學時，畫會自己消失的箭頭和線，並顯示你按了哪些快捷鍵。**這一頁只有 Windows 版**，macOS 版請到 [v1.0.2](https://github.com/Oliver0804/LivePen/releases/tag/v1.0.2)。

## 下載

1. 下載 [LivePen-Windows-1.0.2-x64-preview.zip](https://github.com/Oliver0804/LivePen/releases/download/windows-v1.0.2-preview/LivePen-Windows-1.0.2-x64-preview.zip)，解壓縮到一個新資料夾。不需要安裝。
2. 打開 `LivePen.exe`。出現「Windows 已保護您的電腦」時，先核對 SHA-256，確認相同再按「其他資訊 › 仍要執行」。

適用 Windows 10 22H2 以上與 Windows 11，x64。

SHA-256 寫在版本頁面，以及同名的 `.sha256` 檔。在 PowerShell 核對：`Get-FileHash .\LivePen-Windows-1.0.2-x64-preview.zip`

## 快速上手

| 快捷鍵 | 功能 |
|---|---|
| 按住 Ctrl+Alt+F1 | 按住時用滑鼠拖曳畫圖 |
| Ctrl+Alt+F2 | 開關持續畫圖模式，按 Esc 離開 |
| Ctrl+Alt+F7 | 開關鍵盤顯示 |
| **Ctrl+Alt+F9** | **全部隱藏／恢復，輸入密碼前請先按** |

筆電可能要同時按 Fn。完整教學見[使用說明](https://github.com/Oliver0804/LivePen/blob/main/windows/docs/使用說明.md)。

## 測過什麼

這個 zip 由 GitHub Actions 建置，並在 Windows Server 2022、2025 和 Windows 11 ARM 虛擬機上通過自動測試，包括畫面上的箭頭與淡出、點擊穿透、標準密碼欄、Edge 和 Chrome 的密碼欄。

**這些都不是真人在實體電腦上的測試。** OBS、多螢幕、不同縮放比例、KiCad、FreeCAD、真正的 Windows 10 等都還沒測過，詳見[測試紀錄](https://github.com/Oliver0804/LivePen/blob/main/windows/docs/測試紀錄.md)。

## 請幫忙測試

照[實機確認清單](https://github.com/Oliver0804/LivePen/blob/main/windows/docs/實機確認清單.md)做一遍約 10 分鐘，不需要技術背景，再到 [GitHub Issues](https://github.com/Oliver0804/LivePen/issues) 告訴我們結果。請不要貼上含有密碼或私人內容的截圖。
