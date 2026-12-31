// The glass: a small, strongly blurred copy of each screen's wallpaper (240 pixels wide,
// about 130 KB) and the colour that stands out in it.
#include "core.h"
#include <shobjidl.h>

static vector<Wall> walls;
Col wall_accent = rgb(0x8a8cff);

static void blur(vector<uint32_t>& px, int w, int h, int rad) {
    vector<uint32_t> tmp(px.size());
    auto pass = [&](vector<uint32_t>& a, vector<uint32_t>& b, int n, int lines, int step, int next) {
        for (int l = 0; l < lines; ++l) {
            int sum[3]{};
            auto at = [&](int i) { return a[l * next + std::clamp(i, 0, n - 1) * step]; };
            for (int i = -rad; i <= rad; ++i)
                for (int c = 0; c < 3; ++c) sum[c] += (at(i) >> (c * 8)) & 255;
            for (int i = 0; i < n; ++i) {
                uint32_t o = 0xff000000;
                for (int c = 0; c < 3; ++c) {
                    o |= (uint32_t)(sum[c] / (2 * rad + 1)) << (c * 8);
                    sum[c] += (int)((at(i + rad + 1) >> (c * 8)) & 255) - (int)((at(i - rad) >> (c * 8)) & 255);
                }
                b[l * next + i * step] = o;
            }
        }
    };
    for (int n = 0; n < 3; ++n) pass(px, tmp, w, h, 1, w), pass(tmp, px, h, w, w, 1);
}

static Col accent_of(const vector<uint32_t>& px) {
    float bins[24][4]{};
    for (uint32_t p : px) {
        float r = ((p >> 16) & 255) / 255.f, g = ((p >> 8) & 255) / 255.f, b = (p & 255) / 255.f;
        float hi = std::max({r, g, b}), lo = std::min({r, g, b}), d = hi - lo;
        if (d < .08f || hi < .15f) continue;
        float hue = hi == r ? fmodf((g - b) / d + 6, 6) : hi == g ? (b - r) / d + 2 : (r - g) / d + 4;
        float q = (d / hi) * (d / hi) * hi;
        float* k = bins[(int)(hue * 4) % 24];
        k[0] += r * q, k[1] += g * q, k[2] += b * q, k[3] += q;
    }
    int best = -1;
    float top = 0;
    for (int i = 0; i < 24; ++i) {
        float v = bins[i][3] + .5f * (bins[(i + 1) % 24][3] + bins[(i + 23) % 24][3]);
        if (v > top && bins[i][3] > 0) top = v, best = i;
    }
    if (best < 0 || top < px.size() * .002f) return rgb(0x8a9bff); // a grey picture
    float* k = bins[best];
    Col c{k[0] / k[3], k[1] / k[3], k[2] / k[3], 1};
    float hi = std::max({c.r, c.g, c.b});
    c.r /= hi, c.g /= hi, c.b /= hi;               // bright
    return mix(c, rgb(0xffffff), .22f);            // and a little soft
}

bool picture_read(const wstring& path, int w, int h, vector<uint32_t>& out) {
    ComPtr<IWICBitmapDecoder> d;
    ComPtr<IWICBitmapFrameDecode> f;
    ComPtr<IWICBitmapScaler> s;
    ComPtr<IWICFormatConverter> c;
    ComPtr<IWICBitmapClipper> cl;
    if (path.empty() || FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &f))) return false;
    UINT iw, ih;
    f->GetSize(&iw, &ih);
    if (!iw || !ih) return false;
    float k = std::max((float)w / iw, (float)h / ih);
    UINT sw = std::max(w, (int)std::lround(iw * k)), sh = std::max(h, (int)std::lround(ih * k));
    wic->CreateBitmapScaler(&s), wic->CreateFormatConverter(&c), wic->CreateBitmapClipper(&cl);
    WICRect r{(int)(sw - w) / 2, (int)(sh - h) / 2, w, h};
    if (FAILED(s->Initialize(f.Get(), sw, sh, WICBitmapInterpolationModeFant)) || FAILED(cl->Initialize(s.Get(), &r)) ||
        FAILED(c->Initialize(cl.Get(), GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    out.assign((size_t)w * h, 0);
    if (FAILED(c->CopyPixels(nullptr, w * 4, (UINT)out.size() * 4, (BYTE*)out.data()))) return false;
    for (auto& p : out) p |= 0xff000000;
    return true;
}

// The wallpaper of the sample pictures: soft hills under a violet evening sky.
vector<uint32_t> demo_wall(int w, int h) {
    vector<uint32_t> o((size_t)w * h);
    auto sm = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float u = (float)x / w, v = (float)y / h;
            Col c = mix(mix(rgb(0x1a1446), rgb(0x4a2a8f), u), mix(rgb(0xe0567d), rgb(0xffa45e), u), sm(.05f, .95f, v + .12f * sinf(u * 3)));
            float sun = expf(-14 * ((u - .72f) * (u - .72f) * 2.6f + (v - .46f) * (v - .46f)));
            c = mix(c, rgb(0xffe2a8), .75f * sun);
            const unsigned hill[] = {0x7a3c8e, 0x54307f, 0x34235f, 0x1c163c};
            for (int i = 0; i < 4; ++i) {
                float top = .58f + i * .105f + .055f * sinf(u * (3.1f + i * 1.3f) + i * 1.9f) + .02f * sinf(u * 9 + i);
                c = mix(c, mix(rgb(hill[i]), rgb(0xff9a76), .18f * (1 - i / 4.f) * (1 - sm(top, top + .2f, v))), sm(top - .0012f, top + .0012f, v));
            }
            o[(size_t)y * w + x] = 0xff000000 | (unsigned)(c.r * 255) << 16 | (unsigned)(c.g * 255) << 8 | (unsigned)(c.b * 255);
        }
    return o;
}

Wall* wall_of(HMONITOR m) {
    for (auto& w : walls) if (w.mon == m) return &w;
    return walls.empty() ? nullptr : &walls[0];
}

void wall_load() {
    walls.clear(), plates_drop();
    auto add = [](HMONITOR m, vector<uint32_t> px, int w, int h, bool main) {
        if (main) wall_accent = accent_of(px);
        blur(px, w, h, std::max(1, (int)(cfg.f("look.blur", .5f) * 12)));
        for (auto& p : px) { // blurring makes grey, so give some colour back
            int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255, l = (r * 2 + g * 5 + b) / 8;
            auto f = [&](int c) { return (uint32_t)std::clamp(l + (c - l) * 13 / 10, 0, 255); };
            p = 0xff000000 | f(r) << 16 | f(g) << 8 | f(b);
        }
        Wall x;
        x.mon = m, x.w = w, x.h = h;
        x.bmp = make_bitmap(px.data(), w, h);
        x.px = std::move(px);
        walls.push_back(std::move(x));
    };
    if (demo) { add(nullptr, demo_wall(240, 135), 240, 135, true); theme_update(); return; }

    ComPtr<IDesktopWallpaper> dw;
    CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw));
    std::map<std::pair<LONG, LONG>, wstring> pics;
    COLORREF back = 0;
    if (dw) {
        UINT n = 0;
        dw->GetMonitorDevicePathCount(&n);
        dw->GetBackgroundColor(&back);
        for (UINT i = 0; i < n; ++i) {
            PWSTR who = nullptr, pic = nullptr;
            RECT r;
            if (SUCCEEDED(dw->GetMonitorDevicePathAt(i, &who)) && SUCCEEDED(dw->GetMonitorRECT(who, &r)) && SUCCEEDED(dw->GetWallpaper(who, &pic)) && pic) pics[{r.left, r.top}] = pic;
            CoTaskMemFree(who), CoTaskMemFree(pic);
        }
    }
    struct Ctx { std::map<std::pair<LONG, LONG>, wstring>* pics; decltype(add)* add; COLORREF back; } ctx{&pics, &add, back};
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT r, LPARAM l) -> BOOL {
        auto& c = *(Ctx*)l;
        int w = 240, h = std::max(40, (int)(240 * (r->bottom - r->top) / std::max(1L, r->right - r->left)));
        vector<uint32_t> px;
        wchar_t any[MAX_PATH]{};
        SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, any, 0);
        wchar_t app[MAX_PATH]{};
        SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, app);
        wstring live = live_of(m); // what moves there is what shines through the glass
        if (live.rfind(L"gif:", 0) == 0 || live.rfind(L"pic:", 0) == 0 ? picture_read(live.substr(4), w, h, px) : live.rfind(L"vid:", 0) == 0 ? film_still(live.substr(4), w, h, px) : !live.empty() && (live.rfind(L"make:", 0) || made_scene(live, 64, 36))) {
            if (px.empty()) {
                px = pic_pixels(w, h, [&](Pic& p) { scene_still(p, live, w, h); });
                for (auto& p : px) p |= 0xff000000;
            }
        } else if (!picture_read((*c.pics)[{r->left, r->top}], w, h, px) && !picture_read(any, w, h, px) && !picture_read(wstring(app) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper", w, h, px))
            px.assign((size_t)w * h, 0xff000000 | GetRValue(c.back) << 16 | GetGValue(c.back) << 8 | GetBValue(c.back));
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        (*c.add)(m, std::move(px), w, h, mi.dwFlags & MONITORINFOF_PRIMARY);
        return TRUE;
    }, (LPARAM)&ctx);
    theme_update();
}
