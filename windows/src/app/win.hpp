// Win32 共用小工具
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "../core/settings.hpp"

namespace lp {

template <class T> class Com {
    T* p_ = nullptr;
public:
    Com() = default;
    Com(const Com& o) : p_(o.p_) { if (p_) p_->AddRef(); }
    Com(Com&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ~Com() { reset(); }
    Com& operator=(Com o) noexcept { std::swap(p_, o.p_); return *this; }
    void reset() { if (p_) { auto* t = p_; p_ = nullptr; t->Release(); } }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    T** out() { reset(); return &p_; }
    void** outVoid() { return reinterpret_cast<void**>(out()); }
};

std::wstring wide(const std::string& s);
std::string utf8(const std::wstring& s);
double now(); // 秒，單調遞增

inline Rect toRect(const RECT& r) { return {double(r.left), double(r.top), double(r.right - r.left), double(r.bottom - r.top)}; }
inline RECT toRECT(const Rect& r) { return {LONG(std::floor(r.x)), LONG(std::floor(r.y)), LONG(std::ceil(r.right())), LONG(std::ceil(r.bottom()))}; }

/// 有 C++ 物件接手訊息的視窗
class Window {
public:
    virtual ~Window() { destroy(); }
    Window() = default;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    HWND hwnd() const { return hwnd_; }
    void destroy() { if (hwnd_) { HWND h = hwnd_; hwnd_ = nullptr; SetWindowLongPtrW(h, GWLP_USERDATA, 0); DestroyWindow(h); } }
protected:
    bool create(const wchar_t* cls, const wchar_t* title, DWORD ex, DWORD style, const RECT& r, HWND parent = nullptr);
    virtual LRESULT handle(UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(hwnd_, m, w, l); }
    HWND hwnd_ = nullptr;
private:
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
};

/// 單次計時器。平常沒有任何計時器存在，所以閒置時不會被喚醒。
class Timers {
public:
    void attach(HWND h) { hwnd_ = h; }
    UINT_PTR after(double seconds, std::function<void()> f);
    void cancel(UINT_PTR& id);
    void fire(UINT_PTR id);
    size_t active() const { return map_.size(); }
private:
    HWND hwnd_ = nullptr;
    UINT_PTR next_ = 100;
    std::map<UINT_PTR, std::function<void()>> map_;
};
Timers& timers();

struct Screen {
    HMONITOR handle;
    Rect frame, work;
    double scale;
    bool primary;
    std::string id;
    std::wstring name;
};
std::vector<Screen> screens(); // 主螢幕在最前面
Screen screenAt(POINT p);      // 最接近的螢幕

/// 不搶焦點、不出現在工作列與 Alt+Tab 的最上層視窗
inline constexpr DWORD overlayExStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
inline constexpr DWORD passThroughExStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT;
/// 切換滑鼠穿透。base 是其餘的延伸樣式
void setPassThrough(HWND h, DWORD base, bool on);
/// 避免 Windows 把蓋滿螢幕的覆蓋層當成全螢幕軟體（工作列會因此退到後面）
void markNotFullscreen(HWND h);

std::wstring exePath();
std::string processPath(DWORD pid);
/// 視窗所屬的軟體；會處理 UWP 外框程式
std::string appIdOf(HWND h);
std::wstring describeExe(const std::string& path); // 檔案說明，例如「KiCad」
bool isElevatedAboveUs(HWND h);

} // namespace lp
