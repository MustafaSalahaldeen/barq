// A figure that is drawn once and then only copied, for moving wallpapers (scenes.cpp, workshop.cpp).
#pragma once
#include "core.h"
#include <emmintrin.h>

struct Cut { // drawn once, then only copied, dot onto dot: much quicker than letting Direct2D do it again
    uint64_t key = ~0ull;
    int x = 0, y = 0, w = 0, h = 0;        // where it lies, from the middle of the whole figure
    vector<uint32_t> px;
    void make(uint64_t k, Rc box, const std::function<void(Pic&)>& f);
    void put(uint32_t* to, RECT c, int X, int Y, float lean = 0) const { // c: the part of the screen that is kept in "to"; lean: each row a little further than the one below
        const int X0 = X, n = c.right - c.left;
        for (int v = std::max<int>(c.top, Y + y); v < std::min<int>(c.bottom, Y + y + h); ++v) {
            X = X0 + (int)lroundf((Y - v) * lean);
            int l = std::max<int>(c.left, X + x), r = std::min<int>(c.right, X + x + w);
            const uint32_t* s = px.data() + (size_t)(v - Y - y) * w - X - x;
            uint32_t* d = to + (size_t)(v - c.top) * n - c.left;
            int u = l;
            const __m128i zero = _mm_setzero_si128(), full = _mm_set1_epi16(256), high = _mm_set1_epi32((int)0xff000000);
            for (; u + 4 <= r; u += 4) { // four at a time
                __m128i p = _mm_loadu_si128((const __m128i*)(s + u)), al = _mm_and_si128(p, high);
                if (_mm_movemask_epi8(_mm_cmpeq_epi32(p, zero)) == 0xffff) continue;
                if (_mm_movemask_epi8(_mm_cmpeq_epi32(al, high)) != 0xffff) {
                    __m128i q = _mm_loadu_si128((const __m128i*)(d + u)), lo = _mm_unpacklo_epi8(p, zero), hi = _mm_unpackhi_epi8(p, zero);
                    auto rest = [&](__m128i v) { return _mm_sub_epi16(full, _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, 0xff), 0xff)); };
                    __m128i ql = _mm_srli_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(q, zero), rest(lo)), 8), qh = _mm_srli_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(q, zero), rest(hi)), 8);
                    p = _mm_adds_epu8(p, _mm_packus_epi16(ql, qh));
                }
                _mm_storeu_si128((__m128i*)(d + u), p);
            }
            for (; u < r; ++u) {
                uint32_t p = s[u], a = p >> 24;
                if (a == 255) d[u] = p;
                else if (a) {
                    uint32_t q = d[u], o = 256 - a;
                    d[u] = p + (((q & 0xff00ff) * o >> 8) & 0xff00ff) + (((q >> 8 & 0xff00ff) * o) & 0xff00ff00);
                }
            }
        }
    }
};
inline void Cut::make(uint64_t k, Rc q, const std::function<void(Pic&)>& f) {
    if (k == key) return;
    PROF("cut");
    static ComPtr<IWICBitmap> b;
    static ComPtr<ID2D1RenderTarget> t;
    static int tw = 0, th = 0;
    key = k, x = (int)floorf(q.x), y = (int)floorf(q.y), w = std::max(1, (int)ceilf(q.r()) - x), h = std::max(1, (int)ceilf(q.b()) - y), px.assign((size_t)w * h, 0);
    if (w > tw || h > th) {
        tw = std::max(tw, w + 32), th = std::max(th, h + 32), t.Reset(), b.Reset();
        auto pr = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(wic->CreateBitmap(tw, th, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &b)) || FAILED(d2->CreateWicBitmapRenderTarget(b.Get(), pr, &t))) { tw = th = 0; return; }
    }
    t->BeginDraw(), t->SetTransform(D2D1::Matrix3x2F::Identity()), t->PushAxisAlignedClip({0, 0, (float)w, (float)h}, D2D1_ANTIALIAS_MODE_ALIASED), t->Clear(D2D1::ColorF(0, 0));
    { Pic p(t.Get()); p.push((float)-x, (float)-y), f(p), p.pop(); }
    t->PopAxisAlignedClip();
    if (FAILED(t->EndDraw())) { tw = th = 0; return; }
    WICRect r{0, 0, w, h};
    b->CopyPixels(&r, w * 4, (UINT)px.size() * 4, (BYTE*)px.data());
}
inline uint64_t hash(std::initializer_list<int> v) { uint64_t h = 1469598103934665603ull; for (int i : v) h = (h ^ (uint32_t)i) * 1099511628211ull; return h; }
