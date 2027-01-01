// DirectComposition：畫好的內容交給系統合成，淡出由 DWM 執行，程式不必逐格重繪。
#pragma once
#include "gfx.hpp"
#include <dcomp.h>

namespace lp {

using Visual = Com<IDCompositionVisual2>;

class Compositor {
public:
    /// 第一次需要時才建立顯示卡資源
    bool ensure();
    bool ready() const { return bool(dev_); }
    /// 顯示卡重設或驅動更新後，丟掉全部資源；onLost 要負責重建畫面
    std::function<void()> onLost;

    Com<IDCompositionTarget> target(HWND h);
    Visual visual();
    Com<IDCompositionSurface> surface(int w, int h);
    Com<IDCompositionSurface> sparseSurface(int w, int h); // 只有畫過的區塊才佔記憶體
    /// 重畫 area（整數化並限制在表面內），其他部分保留
    bool draw(IDCompositionSurface* s, int w, int h, const Rect& area, const std::function<void(ID2D1RenderTarget*)>& f);
    void fade(IDCompositionVisual2* v, double seconds);
    void show(IDCompositionVisual2* v); // 取消淡出
    void commit();
private:
    void check(HRESULT hr);
    void lost();
    Com<IDCompositionDesktopDevice> dev_;
    Com<ID2D1Device> d2d_;
    bool recovering_ = false;
    double retryAt_ = 0;
};
Compositor& comp();

} // namespace lp
