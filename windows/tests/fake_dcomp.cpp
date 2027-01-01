// 只給 Wine 測試用的 dcomp.dll 替身：Wine 沒有實作 DirectComposition。
// 它記錄視覺樹並真的把內容畫進點陣圖，讓覆蓋層、按鍵列與淡出流程能完整跑過；不代表 Windows 的合成結果。
// 不會放進發布檔。
#define UNICODE
#include <windows.h>
#include <d2d1_1.h>
#include <dcomp.h>
#include <algorithm>
#include <vector>

template <class T> struct Base : T {
    LONG n = 1;
    virtual ~Base() = default;
    STDMETHODIMP QueryInterface(REFIID, void** p) override { *p = this; AddRef(); return S_OK; } // 每個物件只有單一繼承鏈
    STDMETHODIMP_(ULONG) AddRef() override { return ULONG(++n); }
    STDMETHODIMP_(ULONG) Release() override { LONG r = --n; if (!r) delete this; return ULONG(r); }
};
#define OK override { return S_OK; }
#define NO override { return E_NOTIMPL; }

static ID2D1Device* g_d2d;
static bool g_drawing;

struct Surface final : Base<IDCompositionVirtualSurface> {
    UINT w, h;
    bool sparse, touched = false;
    ID2D1DeviceContext* dc = nullptr;
    ID2D1Bitmap1* bmp = nullptr;
    Surface(UINT a, UINT b, bool s) : w(a), h(b), sparse(s) {
        g_d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc);
        D2D1_BITMAP_PROPERTIES1 p{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, D2D1_BITMAP_OPTIONS_TARGET, nullptr};
        dc->CreateBitmap({w, h}, nullptr, 0, &p, &bmp);
    }
    ~Surface() override { if (bmp) bmp->Release(); if (dc) dc->Release(); }
    STDMETHODIMP BeginDraw(const RECT* r, REFIID, void** out, POINT* o) override {
        RECT all{0, 0, LONG(w), LONG(h)}, u = r ? *r : all;
        if (g_drawing || !bmp) return E_FAIL;
        if (u.left < 0 || u.top < 0 || u.right > all.right || u.bottom > all.bottom || u.left >= u.right || u.top >= u.bottom) return E_INVALIDARG; // 超出表面必須失敗
        if (!sparse && !touched && !EqualRect(&u, &all)) return E_INVALIDARG;                                                                    // 一般表面第一次必須畫滿
        touched = g_drawing = true;
        dc->SetTarget(bmp);
        dc->BeginDraw();
        *o = {u.left, u.top};
        dc->AddRef();
        *out = dc;
        return S_OK;
    }
    STDMETHODIMP EndDraw() override { if (!g_drawing) return E_FAIL; g_drawing = false; return dc->EndDraw(nullptr, nullptr); }
    STDMETHODIMP SuspendDraw() NO
    STDMETHODIMP ResumeDraw() NO
    STDMETHODIMP Scroll(const RECT*, const RECT*, int, int) NO
    STDMETHODIMP Resize(UINT, UINT) NO
    STDMETHODIMP Trim(const RECT*, UINT) NO
};

struct Visual final : Base<IDCompositionVisual2> {
    std::vector<IDCompositionVisual*> kids;
    bool owned = false;
    ~Visual() override { RemoveAllVisuals(); }
    STDMETHODIMP SetOffsetX(IDCompositionAnimation*) OK
    STDMETHODIMP SetOffsetX(float) OK
    STDMETHODIMP SetOffsetY(IDCompositionAnimation*) OK
    STDMETHODIMP SetOffsetY(float) OK
    STDMETHODIMP SetTransform(IDCompositionTransform*) OK
    STDMETHODIMP SetTransform(const D2D_MATRIX_3X2_F&) OK
    STDMETHODIMP SetTransformParent(IDCompositionVisual*) OK
    STDMETHODIMP SetEffect(IDCompositionEffect*) OK
    STDMETHODIMP SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE) OK
    STDMETHODIMP SetBorderMode(DCOMPOSITION_BORDER_MODE) OK
    STDMETHODIMP SetClip(IDCompositionClip*) OK
    STDMETHODIMP SetClip(const D2D_RECT_F&) OK
    STDMETHODIMP SetContent(IUnknown*) OK
    STDMETHODIMP AddVisual(IDCompositionVisual* v, BOOL, IDCompositionVisual*) override {
        auto* c = static_cast<Visual*>(v);
        if (!v || c->owned) return E_INVALIDARG;
        c->owned = true;
        v->AddRef();
        kids.push_back(v);
        return S_OK;
    }
    STDMETHODIMP RemoveVisual(IDCompositionVisual* v) override {
        auto i = std::find(kids.begin(), kids.end(), v);
        if (i == kids.end()) { OutputDebugStringA("RemoveVisual: 不是子項目"); TerminateProcess(GetCurrentProcess(), 99); }
        kids.erase(i);
        static_cast<Visual*>(v)->owned = false;
        v->Release();
        return S_OK;
    }
    STDMETHODIMP RemoveAllVisuals() override {
        for (auto* v : kids) { static_cast<Visual*>(v)->owned = false; v->Release(); }
        kids.clear();
        return S_OK;
    }
    STDMETHODIMP SetCompositeMode(DCOMPOSITION_COMPOSITE_MODE) OK
    STDMETHODIMP SetOpacityMode(DCOMPOSITION_OPACITY_MODE) OK
    STDMETHODIMP SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY) OK
};
struct Target final : Base<IDCompositionTarget> { STDMETHODIMP SetRoot(IDCompositionVisual*) OK };
struct Animation final : Base<IDCompositionAnimation> {
    STDMETHODIMP Reset() OK
    STDMETHODIMP SetAbsoluteBeginTime(LARGE_INTEGER) OK
    STDMETHODIMP AddCubic(double, float, float, float, float) OK
    STDMETHODIMP AddSinusoidal(double, float, float, float, float) OK
    STDMETHODIMP AddRepeat(double, double) OK
    STDMETHODIMP End(double, float) OK
};
struct Group final : Base<IDCompositionEffectGroup> {
    STDMETHODIMP SetOpacity(IDCompositionAnimation*) OK
    STDMETHODIMP SetOpacity(float) OK
    STDMETHODIMP SetTransform3D(IDCompositionTransform3D*) OK
};
struct Device final : Base<IDCompositionDesktopDevice> {
    STDMETHODIMP Commit() override { return g_drawing ? E_FAIL : S_OK; }
    STDMETHODIMP WaitForCommitCompletion() OK
    STDMETHODIMP GetFrameStatistics(DCOMPOSITION_FRAME_STATISTICS*) NO
    STDMETHODIMP CreateVisual(IDCompositionVisual2** v) override { *v = new Visual; return S_OK; }
    STDMETHODIMP CreateSurfaceFactory(IUnknown*, IDCompositionSurfaceFactory**) NO
    STDMETHODIMP CreateSurface(UINT w, UINT h, DXGI_FORMAT, DXGI_ALPHA_MODE, IDCompositionSurface** s) override { if (!w || !h) return E_INVALIDARG; *s = new Surface(w, h, false); return S_OK; }
    STDMETHODIMP CreateVirtualSurface(UINT w, UINT h, DXGI_FORMAT, DXGI_ALPHA_MODE, IDCompositionVirtualSurface** s) override { *s = new Surface(w, h, true); return S_OK; }
    STDMETHODIMP CreateTranslateTransform(IDCompositionTranslateTransform**) NO
    STDMETHODIMP CreateScaleTransform(IDCompositionScaleTransform**) NO
    STDMETHODIMP CreateRotateTransform(IDCompositionRotateTransform**) NO
    STDMETHODIMP CreateSkewTransform(IDCompositionSkewTransform**) NO
    STDMETHODIMP CreateMatrixTransform(IDCompositionMatrixTransform**) NO
    STDMETHODIMP CreateTransformGroup(IDCompositionTransform**, UINT, IDCompositionTransform**) NO
    STDMETHODIMP CreateTranslateTransform3D(IDCompositionTranslateTransform3D**) NO
    STDMETHODIMP CreateScaleTransform3D(IDCompositionScaleTransform3D**) NO
    STDMETHODIMP CreateRotateTransform3D(IDCompositionRotateTransform3D**) NO
    STDMETHODIMP CreateMatrixTransform3D(IDCompositionMatrixTransform3D**) NO
    STDMETHODIMP CreateTransform3DGroup(IDCompositionTransform3D**, UINT, IDCompositionTransform3D**) NO
    STDMETHODIMP CreateEffectGroup(IDCompositionEffectGroup** g) override { *g = new Group; return S_OK; }
    STDMETHODIMP CreateRectangleClip(IDCompositionRectangleClip**) NO
    STDMETHODIMP CreateAnimation(IDCompositionAnimation** a) override { *a = new Animation; return S_OK; }
    STDMETHODIMP CreateTargetForHwnd(HWND, BOOL, IDCompositionTarget** t) override { *t = new Target; return S_OK; }
    STDMETHODIMP CreateSurfaceFromHandle(HANDLE, IUnknown**) NO
    STDMETHODIMP CreateSurfaceFromHwnd(HWND, IUnknown**) NO
};

extern "C" __declspec(dllexport) HRESULT WINAPI DCompositionCreateDevice2(IUnknown* d, REFIID, void** out) {
    g_d2d = static_cast<ID2D1Device*>(d);
    *out = new Device;
    return S_OK;
}
