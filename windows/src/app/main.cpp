#include "app.hpp"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // 只從系統目錄載入 DLL，避免下載資料夾裡的同名檔案被誤用
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\LivePen.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // 已在執行時再打開一次：直接給設定視窗，系統匣圖示被收起來時也找得到入口
        if (HWND h = FindWindowW(lp::mainClass, nullptr)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(h, RegisterWindowMessageW(lp::showSettingsMessage), 0, 0);
        }
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    int code = 1;
    {
        lp::App app({});
        if (app.start()) code = app.run();
    }
    CloseHandle(mutex);
    return code;
}
