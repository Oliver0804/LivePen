#include "comp.hpp"
#include <d3d11.h>
#include <dxgi.h>

namespace lp {

// 部分 MinGW 標頭沒有替這個介面附上 GUID
static const GUID iidSurface{0xbb8a4953, 0x2c99, 0x4f5a, {0x96, 0xf5, 0x48, 0x19, 0x02, 0x7f, 0xa3, 0xac}};

Compositor& comp() { static Compositor c; return c; }

bool Compositor::ensure() {
    if (dev_) return true;
    if (now() < retryAt_) return false; // 剛失敗過，不要每按一鍵就重試
    Com<ID3D11Device> d3d;
    Com<IDXGIDevice> dxgi;
    HRESULT hr = E_FAIL;
    // 沒有可用的顯示卡（遠端桌面、虛擬機）時改用軟體算圖
    for (auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_SINGLETHREADED, nullptr, 0, D3D11_SDK_VERSION, d3d.out(), nullptr, nullptr);
        if (SUCCEEDED(hr)) break;
    }
    if (SUCCEEDED(hr)) hr = d3d->QueryInterface(__uuidof(IDXGIDevice), dxgi.outVoid());
    if (SUCCEEDED(hr)) hr = gfx::d2d()->CreateDevice(dxgi.get(), d2d_.out());
    if (SUCCEEDED(hr)) hr = DCompositionCreateDevice2(d2d_.get(), __uuidof(IDCompositionDesktopDevice), dev_.outVoid());
    if (FAILED(hr) || !dev_) {
        dev_.reset();
        d2d_.reset();
        retryAt_ = now() + 5;
        return false;
    }
    return true;
}

void Compositor::lost() {
    if (recovering_) return;
    recovering_ = true;
    dev_.reset();
    d2d_.reset();
    // 目前可能正在畫圖函式裡，等它結束再重建
    timers().after(0.05, [this] {
        if (onLost) onLost();
        recovering_ = false;
    });
}
void Compositor::check(HRESULT hr) {
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == D2DERR_RECREATE_TARGET) lost();
}

Com<IDCompositionTarget> Compositor::target(HWND h) {
    Com<IDCompositionTarget> t;
    if (dev_) check(dev_->CreateTargetForHwnd(h, TRUE, t.out()));
    return t;
}
Visual Compositor::visual() {
    Visual v;
    if (dev_) check(dev_->CreateVisual(v.out()));
    return v;
}
Com<IDCompositionSurface> Compositor::surface(int w, int h) {
    Com<IDCompositionSurface> s;
    if (dev_) check(dev_->CreateSurface(UINT(w), UINT(h), DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, s.out()));
    return s;
}
Com<IDCompositionSurface> Compositor::sparseSurface(int w, int h) {
    Com<IDCompositionVirtualSurface> v;
    Com<IDCompositionSurface> s;
    if (dev_) check(dev_->CreateVirtualSurface(UINT(w), UINT(h), DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, v.out()));
    if (v) v->QueryInterface(iidSurface, s.outVoid());
    return s;
}

bool Compositor::draw(IDCompositionSurface* s, int w, int h, const Rect& area, const std::function<void(ID2D1RenderTarget*)>& f) {
    if (!dev_ || !s) return false;
    RECT r = toRECT(area), all{0, 0, w, h}, u;
    if (!IntersectRect(&u, &r, &all)) return true; // 完全在螢幕外
    Com<ID2D1DeviceContext> dc;
    POINT o{};
    HRESULT hr = s->BeginDraw(&u, __uuidof(ID2D1DeviceContext), dc.outVoid(), &o);
    if (FAILED(hr)) { check(hr); return false; }
    // 系統已經替 dc 呼叫 BeginDraw；這裡只需平移到指定位置
    dc->SetDpi(96, 96);
    D2D1_MATRIX_3X2_F m{};
    m._11 = m._22 = 1;
    m._31 = float(o.x - u.left);
    m._32 = float(o.y - u.top);
    dc->SetTransform(&m);
    D2D1_RECT_F clip{float(u.left), float(u.top), float(u.right), float(u.bottom)};
    dc->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
    D2D1_COLOR_F none{0, 0, 0, 0};
    dc->Clear(&none);
    f(dc.get());
    dc->PopAxisAlignedClip();
    dc.reset();
    hr = s->EndDraw();
    check(hr);
    return SUCCEEDED(hr);
}

void Compositor::fade(IDCompositionVisual2* v, double d) {
    if (!dev_ || !v) return;
    d = std::max(d, 0.05);
    Com<IDCompositionAnimation> a;
    Com<IDCompositionEffectGroup> g;
    check(dev_->CreateAnimation(a.out()));
    check(dev_->CreateEffectGroup(g.out()));
    if (!a || !g) return;
    a->AddCubic(0, 1, 0, float(-1 / (d * d)), 0); // 1 − (t/d)²：先慢後快
    a->End(d, 0);
    g->SetOpacity(a.get());
    v->SetEffect(g.get());
}
void Compositor::show(IDCompositionVisual2* v) { if (v) v->SetEffect(nullptr); }
void Compositor::commit() { if (dev_) check(dev_->Commit()); }

} // namespace lp
