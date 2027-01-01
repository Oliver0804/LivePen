# LivePen Windows 版（預覽版）

> ⚠️ **這是預覽版，還沒有在實體 Windows 電腦上由人測試過。** 它可能無法正常使用，不建議直接用在正式直播。
>
> - **密碼可能被觀眾看到。** Windows 沒有系統級的密碼輸入保護，LivePen 只能自己判斷，可能漏掉。直播時輸入密碼前，請先按 **Ctrl+Alt+F9** 全部隱藏，或按 **Ctrl+Alt+F7** 關閉鍵盤顯示。
> - **沒有程式碼簽署。** 可能出現 SmartScreen 或防毒警告。被防毒軟體擋下時，**不要執行，也不要關閉防毒**，請回報給我們。
> - **收不到系統管理員身分軟體的按鍵。**
> - **OBS 請用「顯示器擷取」。** 依 OBS 文件判斷，只有這種方式錄得到 LivePen，但還沒有實際測過。

功能與 macOS 1.0.2 相同的原生 Windows 程式，支援 Windows 10 22H2 以上與 Windows 11（x64）。

- [下載](https://github.com/Oliver0804/LivePen/releases/tag/windows-v1.0.2-preview)
- [回報問題](https://github.com/Oliver0804/LivePen/issues)

- [使用說明](docs/使用說明.md)
- [實機確認清單](docs/實機確認清單.md)（約 10 分鐘，不需要技術背景）
- [測試紀錄](docs/測試紀錄.md)
- [技術決策與查證](docs/技術決策與查證.md)

## 建置

發布的檔案由 GitHub Actions 在 Windows 上建置並測試，步驟見 [`windows.yml`](../.github/workflows/windows.yml)。這個流程只有唯讀權限，不會自動發布。

也可以在 Mac 上交叉編譯並打包，需要 `cmake`、`mingw-w64`、`python3`：

```sh
windows/scripts/build.sh   # 產生 windows/dist/LivePen-Windows-1.0.2-x64-preview.zip
```

在 Windows 上使用 MinGW-w64 GCC 15、CMake 和 Ninja。MSYS2 的 GCC 16.2 目前連結會失敗（缺少 `std::string` 的函式），請先不要用。

## 結構

| 位置 | 內容 |
|---|---|
| `src/core` | 與平台無關的邏輯，Mac 也能測 |
| `src/app` | Win32 視窗、繪圖、輸入 |
| `tests/core_tests.cpp` | 單元測試 |
| `tests/lab.cpp` | 視窗自我檢查、截圖、效能量測；不監聽真實鍵盤 |
| `tests/e2e.cpp` | 端對端測試。**會送出鍵盤滑鼠事件**，只在沒人使用的環境執行 |
| `tests/fake_dcomp.cpp` | 只給 Wine 測試的替身，不會放進發布檔 |

## 與 macOS 版的差異

- 預設快捷鍵是 Ctrl+Alt 加 F 鍵，避開 AltGr。
- Alt 加字母會顯示，因為在 Windows 是選單快捷鍵，不是打字。
- 密碼欄靠逐一查詢，不是系統保證；無法判斷時不顯示。
- 「顯示全部按鍵」在無法確認安全的軟體裡仍不顯示打字內容，要加入清單才會。
- App 用執行檔名稱辨識，清單只有名稱，沒有圖示。
- 工具列用單色底，沒有毛玻璃和淡入效果。
- 不需要授權步驟，但收不到系統管理員身分軟體的按鍵。
