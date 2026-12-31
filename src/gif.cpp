// A short film of a part of the screen as an animated GIF. Every picture holds only what has changed since
// the one before, with colours of its own, and goes to the file at once: memory does not grow with the time.
#include "core.h"
#include <atomic>

// ================================================================ 255 colours for one picture
struct Colours { uint32_t c[256]{}; int n = 0; bool exact = false; std::unordered_map<uint32_t, uint8_t> at; vector<uint16_t> lut;
    uint8_t near_(int i) { // the nearest one, looked for only once
        if (lut[i] < 256) return (uint8_t)lut[i];
        int r = (i >> 10) * 8 + 4, g = (i >> 5 & 31) * 8 + 4, b = (i & 31) * 8 + 4, best = 1 << 30;
        for (int k = 0; k < n; ++k) {
            int dr = r - (int)(c[k] >> 16 & 255), dg = g - (int)(c[k] >> 8 & 255), db = b - (int)(c[k] & 255), d = 3 * dr * dr + 5 * dg * dg + 2 * db * db;
            if (d < best) best = d, lut[i] = (uint16_t)k;
        }
        return (uint8_t)lut[i];
    }
};
static inline int bin_of(int r, int g, int b) { return (r >> 3) << 10 | (g >> 3) << 5 | b >> 3; }
static void colours_of(const vector<uint32_t>& px, Colours& o) { // px: what has changed, 0xffrrggbb; the rest is 0
    o.at.clear(), o.n = 0, o.exact = true;
    uint32_t was = 0;
    for (uint32_t p : px) {
        if (!p || p == was) continue;
        was = p;
        if (o.at.count(p)) continue;
        if (o.n == 255) { o.exact = false; break; }
        o.at[p] = (uint8_t)o.n, o.c[o.n++] = p;
    }
    if (o.exact) return;
    // too many: boxes of similar colours, always the one with the most in it is cut in two
    struct Bin { uint32_t n = 0, r = 0, g = 0, b = 0; };
    vector<Bin> h(32768);
    size_t step = std::max<size_t>(1, px.size() / 400000); // 32 bits are enough for the sums, and it is quicker
    for (size_t i = 0; i < px.size(); i += step) if (uint32_t p = px[i]) { Bin& q = h[bin_of(p >> 16 & 255, p >> 8 & 255, p & 255)]; ++q.n, q.r += p >> 16 & 255, q.g += p >> 8 & 255, q.b += p & 255; }
    vector<uint16_t> list;
    for (int i = 0; i < 32768; ++i) if (h[i].n) list.push_back((uint16_t)i);
    struct Box { int a, b, axis; double weight; };
    auto part = [](int bin, int axis) { return bin >> (10 - 5 * axis) & 31; };
    auto make = [&](int a, int b) {
        int lo[3] = {99, 99, 99}, hi[3] = {-1, -1, -1};
        double n = 0;
        for (int i = a; i < b; ++i) { n += h[list[i]].n; for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], part(list[i], k)), hi[k] = std::max(hi[k], part(list[i], k)); }
        int axis = 0;
        for (int k = 1; k < 3; ++k) if (hi[k] - lo[k] > hi[axis] - lo[axis]) axis = k;
        double wide = hi[axis] - lo[axis];
        return Box{a, b, axis, wide > 0 ? sqrt(n) * wide * wide : 0};
    };
    vector<Box> v = {make(0, (int)list.size())};
    while (v.size() < 255) {
        auto i = std::max_element(v.begin(), v.end(), [](auto& a, auto& b) { return a.weight < b.weight; });
        if (i->weight <= 0) break;
        Box q = *i;
        std::sort(list.begin() + q.a, list.begin() + q.b, [&](uint16_t a, uint16_t b) { return part(a, q.axis) < part(b, q.axis); });
        double all = 0, sum = 0;
        for (int k = q.a; k < q.b; ++k) all += h[list[k]].n;
        int cut = q.a;
        while (cut < q.b - 1 && (sum += h[list[cut]].n) < all / 2) ++cut;
        cut = std::clamp(cut + 1, q.a + 1, q.b - 1);
        *i = make(q.a, cut), v.push_back(make(cut, q.b));
    }
    o.lut.assign(32768, 999), o.n = (int)v.size();
    for (size_t k = 0; k < v.size(); ++k) {
        double n = 0, r = 0, g = 0, b = 0;
        for (int i = v[k].a; i < v[k].b; ++i) { auto& q = h[list[i]]; n += q.n, r += q.r, g += q.g, b += q.b; }
        o.c[k] = 0xff000000 | (uint32_t)(r / n + .5) << 16 | (uint32_t)(g / n + .5) << 8 | (uint32_t)(b / n + .5);
    }
}

// ================================================================ the file
struct GifOut {
    ComPtr<IWICImagingFactory> f; // of this thread
    ComPtr<IWICStream> st;
    ComPtr<IWICBitmapEncoder> en;
    int w = 0, h = 0, frames = 0;
    vector<uint32_t> last;  // how the picture looks so far, as it was seen
    vector<uint8_t> ready;  // the picture that waits until it is known how long it stays
    RECT box{};
    Colours pal;
    bool waits = false, ok = true;
    double since = 0;       // when it was taken, in hundredths of a second

    static void put(IWICMetadataQueryWriter* q, const wchar_t* k, int v, VARTYPE t) {
        PROPVARIANT p;
        PropVariantInit(&p), p.vt = t;
        if (t == VT_UI2) p.uiVal = (USHORT)v; else if (t == VT_BOOL) p.boolVal = v ? VARIANT_TRUE : VARIANT_FALSE; else p.bVal = (BYTE)v;
        q->SetMetadataByName(k, &p);
    }
    static void put(IWICMetadataQueryWriter* q, const wchar_t* k, const char* d, int n) {
        PROPVARIANT p;
        PropVariantInit(&p), p.vt = VT_UI1 | VT_VECTOR, p.caub.cElems = n, p.caub.pElems = (UCHAR*)d;
        q->SetMetadataByName(k, &p);
    }
    bool open(const wstring& file, int w_, int h_) {
        w = w_, h = h_;
        ComPtr<IWICMetadataQueryWriter> q;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(f->CreateStream(&st)) || FAILED(st->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) ||
            FAILED(f->CreateEncoder(GUID_ContainerFormatGif, nullptr, &en)) || FAILED(en->Initialize(st.Get(), WICBitmapEncoderNoCache)) || FAILED(en->GetMetadataQueryWriter(&q))) return ok = false;
        put(q.Get(), L"/logscrdesc/Width", w, VT_UI2), put(q.Get(), L"/logscrdesc/Height", h, VT_UI2);
        put(q.Get(), L"/appext/Application", "NETSCAPE2.0", 11), put(q.Get(), L"/appext/Data", "\3\1\0\0\0", 5); // again and again
        return true;
    }
    void write(int delay) { // the one that waits
        if (!waits || !ok) return;
        waits = false;
        ComPtr<IWICBitmapFrameEncode> fr;
        ComPtr<IWICMetadataQueryWriter> q;
        ComPtr<IWICPalette> p;
        WICPixelFormatGUID pf = GUID_WICPixelFormat8bppIndexed;
        uint32_t c[256];
        memcpy(c, pal.c, sizeof c);
        for (int i = pal.n; i < 256; ++i) c[i] = 0xff000000;
        c[255] = 0; // what stays as it was
        UINT bw = box.right - box.left, bh = box.bottom - box.top;
        ok = SUCCEEDED(en->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(bw, bh)) && SUCCEEDED(fr->SetPixelFormat(&pf)) &&
             SUCCEEDED(f->CreatePalette(&p)) && SUCCEEDED(p->InitializeCustom(c, 256)) && SUCCEEDED(fr->SetPalette(p.Get())) && SUCCEEDED(fr->GetMetadataQueryWriter(&q));
        if (!ok) return;
        put(q.Get(), L"/grctlext/Delay", std::clamp(delay, 2, 60000), VT_UI2), put(q.Get(), L"/grctlext/Disposal", 1, VT_UI1);
        put(q.Get(), L"/grctlext/TransparencyFlag", 1, VT_BOOL), put(q.Get(), L"/grctlext/TransparentColorIndex", 255, VT_UI1);
        put(q.Get(), L"/imgdesc/Left", box.left, VT_UI2), put(q.Get(), L"/imgdesc/Top", box.top, VT_UI2);
        ok = SUCCEEDED(fr->WritePixels(bh, bw, bw * bh, ready.data())) && SUCCEEDED(fr->Commit());
        ++frames;
    }
    void add(const uint32_t* px, double at) { // at: hundredths of a second
        bool first = last.empty();
        if (first) last.assign((size_t)w * h, 0);
        RECT q{w, h, 0, 0};
        for (int y = 0; y < h; ++y) {
            const uint32_t *a = px + (size_t)y * w, *b = last.data() + (size_t)y * w;
            if (!first && !memcmp(a, b, (size_t)w * 4)) continue;
            int l = 0, r = w;
            if (!first) { while (a[l] == b[l]) ++l; while (a[r - 1] == b[r - 1]) --r; }
            q = {std::min(q.left, (LONG)l), std::min(q.top, (LONG)y), std::max(q.right, (LONG)r), (LONG)y + 1};
        }
        if (q.right <= q.left) return; // nothing has moved: the last one simply stays longer
        write((int)std::lround(at) - (int)std::lround(since));
        since = at, box = q, waits = true;
        int bw = q.right - q.left, bh = q.bottom - q.top;
        static thread_local vector<uint32_t> part;
        part.assign((size_t)bw * bh, 0);
        for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) {
            uint32_t p = px[(size_t)(q.top + y) * w + q.left + x] | 0xff000000;
            uint32_t& b = last[(size_t)(q.top + y) * w + q.left + x];
            if (first || (b | 0xff000000) != p) part[(size_t)y * bw + x] = p;
        }
        for (int y = q.top; y < q.bottom; ++y) memcpy(last.data() + (size_t)y * w + q.left, px + (size_t)y * w + q.left, (size_t)bw * 4);
        colours_of(part, pal);
        ready.resize(part.size());
        static const int mesh[16] = {-4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2}; // smooth skies without steps
        uint32_t was = 0;
        uint8_t is = 255;
        for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) {
            size_t i = (size_t)y * bw + x;
            uint32_t p = part[i];
            if (!p) { ready[i] = 255; continue; }
            if (pal.exact) { if (p != was) was = p, is = pal.at[p]; ready[i] = is; continue; }
            int d = mesh[((q.top + y) & 3) * 4 + ((q.left + x) & 3)];
            ready[i] = pal.near_(bin_of(std::clamp((int)(p >> 16 & 255) + d, 0, 255), std::clamp((int)(p >> 8 & 255) + d, 0, 255), std::clamp((int)(p & 255) + d, 0, 255)));
        }
    }
    bool close(double at) { write((int)std::lround(at) - (int)std::lround(since)); return ok && frames && SUCCEEDED(en->Commit()); }
};

// ================================================================ recording
struct Take { // shared by the window and the thread that records
    RECT r{};
    int w = 0, h = 0, fps = 12;
    float secs = 15;
    bool mouse = true;
    wstring file;
    ULONGLONG began = 0;
    std::atomic<bool> stop{false}, drop{false};
    std::atomic<int> frames{0};
};
static void grab_mouse(HDC dc, const Take& t) {
    CURSORINFO c{sizeof c};
    ICONINFO i{};
    if (!GetCursorInfo(&c) || !(c.flags & CURSOR_SHOWING) || !PtInRect(&t.r, c.ptScreenPos) || !GetIconInfo(c.hCursor, &i)) return;
    float k = (float)t.w / (t.r.right - t.r.left);
    DrawIconEx(dc, (int)((c.ptScreenPos.x - t.r.left) * k) - (int)i.xHotspot, (int)((c.ptScreenPos.y - t.r.top) * k) - (int)i.yHotspot, c.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
    if (i.hbmColor) DeleteObject(i.hbmColor);
    if (i.hbmMask) DeleteObject(i.hbmMask);
}
static bool record(std::shared_ptr<Take> t) { // on a thread of its own
    GifOut g;
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), t->w, -t->h, 1, 32, BI_RGB}};
    uint32_t* px = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&px, nullptr, 0);
    if (!b) { DeleteDC(dc); return false; }
    HGDIOBJ old = SelectObject(dc, b);
    bool ok = g.open(t->file, t->w, t->h);
    LARGE_INTEGER fr, a, n;
    QueryPerformanceFrequency(&fr), QueryPerformanceCounter(&a);
    auto now = [&] { QueryPerformanceCounter(&n); return (double)(n.QuadPart - a.QuadPart) / fr.QuadPart; };
    SetStretchBltMode(dc, HALFTONE), SetBrushOrgEx(dc, 0, 0, nullptr);
    double at = 0;
    for (long long i = 0; ok && !t->stop && at < t->secs;) {
        HDC sc = GetDC(nullptr);
        int w = t->r.right - t->r.left, h = t->r.bottom - t->r.top;
#ifdef BARQ_PROF
        if (PathFileExistsW((data_dir() + L"\\shot.test").c_str())) { // for tests: a stage nobody sees has no picture of its own
            static vector<uint32_t> wall;
            if (wall.size() != (size_t)t->w * t->h) wall = demo_wall(t->w, t->h);
            GdiFlush(), memcpy(px, wall.data(), wall.size() * 4);
            for (int q = 0; q < 6; ++q) { RECT c{(LONG)(t->w * (.5 + .4 * sin(at * (1 + q * .3)))), 40 + q * 60, 0, 0}; c.right = c.left + 50, c.bottom = c.top + 40; HBRUSH br = CreateSolidBrush(RGB(40 * q, 200, 255 - 40 * q)); FillRect(dc, &c, br), DeleteObject(br); }
        } else
#endif
        if (w == t->w && h == t->h) BitBlt(dc, 0, 0, w, h, sc, t->r.left, t->r.top, SRCCOPY);
        else StretchBlt(dc, 0, 0, t->w, t->h, sc, t->r.left, t->r.top, w, h, SRCCOPY);
        ReleaseDC(nullptr, sc);
        if (t->mouse) grab_mouse(dc, *t);
        GdiFlush();
        for (size_t k = 0; k < (size_t)t->w * t->h; ++k) px[k] |= 0xff000000;
        g.add(px, at * 100), t->frames = g.frames + 1, ok = g.ok;
        i = std::max(i + 1, (long long)(now() * t->fps + .2)); // too slow for this part of the screen: fewer pictures, the same speed
        while (!t->stop && now() < (double)i / t->fps) Sleep((DWORD)std::clamp(((double)i / t->fps - now()) * 1000, 1., 30.));
        at = now();
    }
    if (ok && !t->drop) ok = g.close(std::min(at, (double)t->secs) * 100);
    SelectObject(dc, old), DeleteObject(b), DeleteDC(dc);
    return ok;
}

struct GifBar;
static std::shared_ptr<Take> take;
static GifBar* bar = nullptr;
static HWND frame_ = nullptr; // the line around the part
static void gif_over(bool drop) { if (take) take->drop = drop, take->stop = true; }
struct GifBar : Surface {
    static constexpr float BW = 316, BH = 48, E = 14;
    GifBar() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override {
        Rc r{E, E, BW, BH};
        shadow(r, 16 * th.radius, E, .16f), glass(r, 16 * th.radius, .75f), hit(id("gifback"), r, nullptr);
        if (!take) return;
        float s_ = std::min(take->secs, (GetTickCount64() - take->began) / 1000.f);
        fill({r.x + 17, r.cy() - 6, 12, 12}, 6, rgb(0xe5484d, (int)(s_ * 2) % 2 ? .45f : 1.f));
        text(L"\u200E" + mmss(s_) + L" / " + mmss(take->secs) + L"\u200E", {r.x + 40, r.y, 100, r.h - 1}, 14, th.text, LEFT, 650);
        fill({r.x + 40, r.b() - 9, 92, 3}, 1.5f, th.fill2), fill({r.x + 40, r.b() - 9, std::max(3.f, 92 * s_ / take->secs), 3}, 1.5f, th.accent);
        button(id("gifstop"), {r.r() - 7 - 36 - 4 - 124, r.y + 6, 124, 36}, 0xE71A, T(L"Stop", L"وقّف"), [] { gif_over(false); }, true);
        iconbtn(id("gifdrop"), {r.r() - 7 - 36, r.y + 6, 36, 36}, 0xE711, [] { gif_over(true); }, T(L"Throw it away", L"ارميه"), 12);
    }
};
static bool copy_file(const wstring& f) { // to paste it into a message
    size_t n = sizeof(DROPFILES) + (f.size() + 2) * 2;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, n);
    if (!g || !OpenClipboard(host)) { if (g) GlobalFree(g); return false; }
    auto* d = (DROPFILES*)GlobalLock(g);
    d->pFiles = sizeof(DROPFILES), d->fWide = TRUE, memcpy(d + 1, f.data(), f.size() * 2);
    GlobalUnlock(g), EmptyClipboard();
    bool ok = SetClipboardData(CF_HDROP, g) != nullptr;
    if (!ok) GlobalFree(g);
    CloseClipboard();
    return ok;
}
static void gif_done(const std::shared_ptr<Take>& t, bool ok) {
    if (take == t) take = nullptr;
    KillTimer(host, 211);
    if (bar) bar->hide(true), bar = nullptr;
    if (frame_) DestroyWindow(frame_), frame_ = nullptr;
    if (t->drop || !ok) DeleteFileW(t->file.c_str());
    if (t->drop) return;
    if (!ok) { note_say({L"", 0xE783, T(L"The GIF could not be saved", L"ما قدرت أحفظ الـ GIF"), T(L"Look at the folder in the settings, Quick tools", L"شوف المجلد بالإعدادات، الأدوات السريعة"), {0, 0, 0, 0}, true}, 6000); return; }
    WIN32_FILE_ATTRIBUTE_DATA a{};
    GetFileAttributesExW(t->file.c_str(), GetFileExInfoStandard, &a);
    auto show = [f = t->file] { note_drop(), run(L"explorer.exe", L"/select,\"" + f + L"\""); };
    note_ask({L"", 0xE8B2, T(L"The GIF is ready", L"الـ GIF جاهز"), L"\u200E" + size_text(a.nFileSizeLow) + L"\u200E  ·  " + t->file.substr(t->file.find_last_of(L'\\') + 1)}, 12000, {
        {T(L"Show", L"ورجيني"), show, true},
        {T(L"Copy", L"انسخه"), [f = t->file] { bool ok = copy_file(f); note_say({L"", (wchar_t)(ok ? 0xE8C8 : 0xE783), ok ? T(L"Copied, paste it into a message", L"انتسخ، الصقه بأي رسالة") : T(L"The clipboard is busy", L"الحافظة مشغولة"), L"", {0, 0, 0, 0}, true}, 2500); }}}, show);
}
static void line_around(RECT r, float k) {
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = DefWindowProcW, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqFrame", c.hbrBackground = CreateSolidBrush(RGB(229, 72, 77));
        RegisterClassW(&c), cls = true;
    }
    int e = std::max(2, (int)(2 * k)), w = r.right - r.left, h = r.bottom - r.top;
    frame_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOACTIVATE, L"BarqFrame", L"", WS_POPUP, r.left - e, r.top - e, w + 2 * e, h + 2 * e, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!frame_) return;
    HRGN a = CreateRectRgn(0, 0, w + 2 * e, h + 2 * e), b = CreateRectRgn(e, e, w + e, h + e); // outside the part, so it is not on the film
    CombineRgn(a, a, b, RGN_DIFF), DeleteObject(b), SetWindowRgn(frame_, a, FALSE);
    SetLayeredWindowAttributes(frame_, 0, 255, LWA_ALPHA), ShowWindow(frame_, SW_SHOWNOACTIVATE);
}
static void gif_start(RECT r) {
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w < 16 || h < 16 || take) return;
    auto t = std::make_shared<Take>();
    float most = cfg.f("gif.size", 1000), k = most > 0 ? std::min(1.f, most / std::max(w, h)) : 1;
    t->r = r, t->w = std::max(1, (int)std::lround(w * k)), t->h = std::max(1, (int)std::lround(h * k));
    t->fps = std::clamp((int)cfg.f("gif.fps", 12), 5, 15), t->secs = std::clamp(cfg.f("gif.secs", 15), 2.f, 15.f), t->mouse = cfg.b("gif.mouse", true);
    t->file = shot_name(L".gif"), t->began = GetTickCount64(), take = t;
    RECT in = r;
    HMONITOR m = MonitorFromRect(&in, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    RECT& q = mi.rcMonitor;
    bar = new GifBar, bar->create(true), bar->mon = m, bar->s = dpi_of(m);
    int bw = (int)((GifBar::BW + 2 * GifBar::E) * bar->s), bh = (int)((GifBar::BH + 2 * GifBar::E) * bar->s), y = r.bottom + bh <= q.bottom ? r.bottom : r.top - bh >= q.top ? r.top - bh : r.bottom - bh;
    bar->place(std::clamp((int)(r.left + r.right - bw) / 2, (int)q.left, std::max((int)q.left, (int)q.right - bw)), y, bw, bh);
    SetWindowDisplayAffinity(bar->h, 0x11); // WDA_EXCLUDEFROMCAPTURE: when there is only room for it inside
    bar->show(true), line_around(r, bar->s);
    SetTimer(host, 211, 250, [](HWND, UINT, UINT_PTR, DWORD) { if (bar) bar->touch(); });
    bg([t] { bool ok = record(t); ui([t, ok] { gif_done(t, ok); }); });
}
void gif_open() { // or stop
    if (take) return gif_over(false);
    shot_pick(T(L"Drag over the part for the GIF  ·  Click: the whole screen  ·  Esc to cancel", L"اسحب فوق الجزء اللي بدك تصوره GIF  ·  كبسة: الشاشة كلها  ·  Esc للإلغاء"), gif_start);
}

bool selftest_gif() {
    wstring file = data_dir() + L"\\t2.gif";
    SHCreateDirectoryExW(nullptr, data_dir().c_str(), nullptr);
    const int W = 120, H = 80;
    vector<vector<uint32_t>> v;
    for (int n = 0; n < 4; ++n) { // a smooth picture with far too many colours, and a small square that moves over it
        vector<uint32_t> px(W * H);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) px[y * W + x] = 0xff000000 | (x * 2) << 16 | (y * 3) << 8 | (x + y);
        for (int y = 20; y < 40; ++y) for (int x = 10 + n * 25; x < 30 + n * 25; ++x) px[y * W + x] = 0xff20e060;
        v.push_back(px);
        if (n == 1) v.push_back(px); // one where nothing happens
    }
    {
        GifOut g;
        if (!g.open(file, W, H)) return false;
        for (size_t i = 0; i < v.size(); ++i) g.add(v[i].data(), i * 8.);
        if (!g.close(v.size() * 8.) || g.frames != 4) return false;
    }
    bool ok;
    {
        Gif g;
        ok = g.open(file) && g.n == 4 && g.w == W && g.h == H;
        static const int stays[] = {80, 160, 80, 80}, which[] = {0, 1, 3, 4};
        for (int n = 0; n < 4 && ok; ++n) {
            ok &= g.next() == stays[n];
            int far_ = 0;
            for (int i = 0; i < W * H; ++i) for (int c = 0; c < 24; c += 8) far_ = std::max(far_, std::abs((int)(g.px[i] >> c & 255) - (int)(v[which[n]][i] >> c & 255)));
            ok &= far_ < 26 && g.px[25 * W + 15 + n * 25] == 0xff20e060; // few colours are exact, many are near
        }
        ok &= g.last.right - g.last.left < 60 && g.last.bottom - g.last.top == 20; // only what has changed
    }
    DeleteFileW(file.c_str());
    return ok;
}
