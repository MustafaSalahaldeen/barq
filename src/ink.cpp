// Drawing on the screen itself: a see-through layer over the screen the mouse is on, with a pen, a marker,
// arrows and boxes. It is there only while somebody draws; what is drawn can fade by itself.
#include "core.h"

enum { ARROW, BOX, PEN, MARKER, ERASER, HAND, TOOLS }; // the first three as in shot.cpp
struct Ink {
    int kind = PEN;
    vector<P2> p;
    Col c{};
    float w = 4;
    ULONGLONG at = 0; // when it was finished
    RECT box() const { return mark_box(kind == MARKER ? PEN : kind, p, w); }
    void draw(Pic& t, float a) const { mark_draw(t, kind == MARKER ? PEN : kind, p, fade(c, a), w); }
    bool near_(P2 q, float d) const { // does the eraser touch it?
        d += w / 2;
        auto line = [&](P2 a, P2 b) {
            float x = b.x - a.x, y = b.y - a.y, l = x * x + y * y, t = l > 0 ? std::clamp(((q.x - a.x) * x + (q.y - a.y) * y) / l, 0.f, 1.f) : 0;
            float X = a.x + x * t - q.x, Y = a.y + y * t - q.y;
            return X * X + Y * Y <= d * d;
        };
        P2 a = p[0], b = p.back();
        if (kind == BOX) return line(a, {b.x, a.y}) || line({b.x, a.y}, b) || line(b, {a.x, b.y}) || line({a.x, b.y}, a);
        if (p.size() == 1) return line(a, a);
        for (size_t i = 1; i < p.size(); ++i) if (line(p[i - 1], p[i])) return true;
        return false;
    }
};
using Inks = vector<std::shared_ptr<Ink>>;
static const unsigned colours[] = {0xff4757, 0xffc53d, 0x2ed573, 0x3ea6ff, 0xffffff, 0x101014};
static constexpr uint32_t THIN = 0x01000000; // not quite see-through: only so the layer gets the mouse

struct InkBar;
static void CALLBACK fade_timer(HWND, UINT, UINT_PTR, DWORD);
struct Layer {
    HWND h = nullptr;
    RECT r{};
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    uint32_t* px = nullptr;
    int w = 0, hh = 0, tool = PEN, col = 0, size = 1;
    float k = 1;
    Inks marks;
    vector<Inks> undo, redo;
    Ink now;
    bool drawing = false, wiping = false, wiped = false;
    InkBar* bar = nullptr;

    float width(int t) const { float q = (size == 0 ? 2.5f : size == 1 ? 4.5f : 8.f) * k; return t == MARKER ? q * 3.4f : q; }
    float left(const Ink& m, ULONGLONG t) const { // how much of it is still there
        if (!cfg.b("ink.fade", false)) return 1;
        float s = (t - m.at) / 1000.f - std::clamp(cfg.f("ink.secs", 4), 1.f, 60.f);
        return s <= 0 ? 1 : std::max(0.f, 1 - s / .7f);
    }
    void out(const RECT* part) {
        POINT to{r.left, r.top}, from{};
        SIZE z{w, hh};
        BLENDFUNCTION b{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UPDATELAYEREDWINDOWINFO u{sizeof u, nullptr, &to, &z, dc, &from, 0, &b, ULW_ALPHA, part};
        UpdateLayeredWindowIndirect(h, &u);
    }
    void redraw(RECT q) { // this part of it anew
        RECT all{0, 0, w, hh};
        InflateRect(&q, 2, 2);
        if (!IntersectRect(&q, &q, &all)) return;
        ULONGLONG t = GetTickCount64();
        int cw = q.right - q.left, ch = q.bottom - q.top;
        auto v = pic_pixels(cw, ch, [&](Pic& p) {
            p.push((float)-q.left, (float)-q.top);
            RECT x;
            for (auto& m : marks) if (RECT b = m->box(); IntersectRect(&x, &b, &q)) m->draw(p, left(*m, t) * (m->kind == MARKER ? .42f : 1));
            if (drawing) now.draw(p, now.kind == MARKER ? .42f : 1);
            p.pop();
        });
        GdiFlush();
        for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) { uint32_t c = v[(size_t)y * cw + x]; px[(size_t)(q.top + y) * w + q.left + x] = c >> 24 ? c : THIN; }
        out(&q);
    }
    void redraw_all() { redraw({0, 0, w, hh}); }
    void before() { undo.push_back(marks), redo.clear(); if (undo.size() > 60) undo.erase(undo.begin()); } // the marks themselves are shared
    void back(vector<Inks>& from, vector<Inks>& to) {
        if (from.empty() || drawing) return;
        to.push_back(marks), marks = from.back(), from.pop_back();
        for (auto& m : marks) m->at = GetTickCount64();
        redraw_all(), clock(), touch();
    }
    void clear() { if (marks.empty()) return; before(), marks.clear(), redraw_all(), touch(); }
    void wipe(P2 f) {
        for (size_t i = marks.size(); i-- > 0;) if (marks[i]->near_(f, 9 * k)) {
            if (!wiped) before(), wiped = true;
            RECT b = marks[i]->box();
            marks.erase(marks.begin() + i), redraw(b), touch();
        }
    }
    void clock() { // wakes up when the next one begins to fade
        if (!cfg.b("ink.fade", false) || marks.empty()) { KillTimer(host, 212); return; }
        ULONGLONG t = GetTickCount64();
        float secs = std::clamp(cfg.f("ink.secs", 4), 1.f, 60.f);
        long long ms = 100000;
        for (auto& m : marks) ms = std::min(ms, (long long)(m->at + (ULONGLONG)(secs * 1000)) - (long long)t);
        SetTimer(host, 212, (UINT)std::max(33LL, ms), fade_timer);
    }
    void fading() {
        ULONGLONG t = GetTickCount64();
        RECT all{};
        bool gone = false;
        for (size_t i = marks.size(); i-- > 0;) {
            float a = left(*marks[i], t);
            if (a >= 1) continue;
            RECT b = marks[i]->box();
            UnionRect(&all, &all, &b);
            if (a > 0) continue;
            auto m = marks[i];
            for (auto* v : {&undo, &redo}) for (auto& q : *v) std::erase(q, m);
            marks.erase(marks.begin() + i), gone = true;
        }
        if (all.right > all.left) redraw(all);
        if (gone) touch();
        clock();
    }
    void set_tool(int t) {
        tool = t, keep();
        LONG ex = GetWindowLongW(h, GWL_EXSTYLE); // with the hand the PC can be used as always
        SetWindowLongW(h, GWL_EXSTYLE, t == HAND ? ex | WS_EX_TRANSPARENT : ex & ~WS_EX_TRANSPARENT);
        if (t != HAND) activate(h);
        touch();
    }
    void keep() { cfg.keep("ink.look", fmt(L"%d,%d,%d", tool == HAND ? PEN : tool, col, size)); }
    void touch();
    ~Layer() { if (dc) DeleteDC(dc); if (bmp) DeleteObject(bmp); }
};
static Layer* layer = nullptr;
static void CALLBACK fade_timer(HWND, UINT, UINT_PTR, DWORD) { if (layer) layer->fading(); }
static void ink_close();
struct InkBar : Surface {
    static constexpr float BH = 48, E = 14, BW = 6 * 38 + 12 + 6 * 26 + 12 + 3 * 28 + 12 + 5 * 38 + 14;
    POINT grab{};
    InkBar() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override {
        Rc r{E, E, BW, BH};
        shadow(r, 16 * th.radius, E, .16f), glass(r, 16 * th.radius, .75f);
        hit(id("inkback"), r, [this](const Ev& e) { // it can be put somewhere else
            POINT p;
            GetCursorPos(&p);
            if (e.kind == DOWN) grab = {p.x - px, p.y - py};
            else place(p.x - grab.x, p.y - grab.y, pw, ph);
        }, DOWN | DRAG);
        if (!layer) return;
        float x = r.x + 7, y = r.y + 6;
        static const int order[] = {PEN, MARKER, ARROW, BOX, ERASER, HAND};
        const wchar_t* tip[] = {T(L"Arrow  3", L"سهم  3"), T(L"Box  4", L"مربع  4"), T(L"Pen  1", L"قلم  1"), T(L"Marker  2", L"قلم فسفوري  2"), T(L"Eraser  5", L"ممحاة  5"), T(L"Use the PC, the drawing stays  6", L"استعمل الجهاز والرسم بضل  6")};
        for (int i : order) {
            Rc c{x, y, 36, 36};
            uint64_t q = id("inktool", i);
            float o = to(q, layer->tool == i ? 1.f : 0.f, 24), cx = c.cx(), cy = c.cy();
            fill(c, 10 * th.radius, mix(fade(th.fill2, hov(q)), th.accent, o));
            Col t = mix(th.text, th.on_accent, o);
            if (i == ARROW) line(cx - 7, cy + 7, cx + 6, cy - 6, t, 2), line(cx - 2, cy - 7, cx + 7, cy - 7, t, 2), line(cx + 7, cy - 7, cx + 7, cy + 2, t, 2);
            else if (i == BOX) stroke({cx - 8, cy - 7, 16, 14}, 3, t, 2);
            else glyph(i == PEN ? 0xED63 : i == MARKER ? 0xE7E6 : i == ERASER ? 0xE75C : 0xE962, c, 16, t);
            hit(q, c, [i](const Ev&) { if (layer) layer->set_tool(i); }, CLICK, tip[i]), x += 38;
        }
        auto gap = [&] { x += 5, line(x, y + 8, x, y + 28, th.line), x += 7; };
        gap();
        for (int i = 0; i < 6; ++i, x += 26) {
            Rc c{x + 3, y + 8, 20, 20};
            uint64_t q = id("inkcol", i);
            fill(c.in(-1.5f * hov(q)), 12, rgb(colours[i])), stroke(c.in(-1.5f * hov(q)), 12, th.line, 1);
            if (layer->col == i) stroke(c.in(-3.5f), 14, th.text, 2);
            hit(q, {x, y, 26, 36}, [i](const Ev&) { if (layer) { layer->col = i; if (layer->tool >= ERASER) layer->set_tool(PEN); layer->keep(), layer->touch(); } });
        }
        gap();
        for (int i = 0; i < 3; ++i, x += 28) {
            Rc c{x, y + 4, 28, 28};
            uint64_t q = id("inksize", i);
            float d = 5 + i * 4.f;
            fill(c, 9 * th.radius, layer->size == i ? th.fill2 : fade(th.fill2, hov(q) * .6f)), fill({c.cx() - d / 2, c.cy() - d / 2, d, d}, d / 2, layer->size == i ? th.text : th.dim);
            hit(q, c, [i](const Ev&) { if (layer) layer->size = i, layer->keep(), layer->touch(); }, CLICK, i == 0 ? T(L"Thin", L"رفيع") : i == 1 ? T(L"Medium", L"وسط") : T(L"Thick", L"عريض"));
        }
        gap();
        bool f = cfg.b("ink.fade", false);
        Rc c{x, y, 36, 36};
        float o = to(id("inkfade") ^ 5, f ? 1.f : 0.f, 24);
        fill(c, 10 * th.radius, mix(fade(th.fill2, hov(id("inkfade"))), th.accent, o)), glyph(0xE823, c, 15, mix(th.dim, th.on_accent, o));
        hit(id("inkfade"), c, [f](const Ev&) { if (layer) for (auto& m : layer->marks) m->at = GetTickCount64(); cfg.set("ink.fade", !f); if (layer) layer->clock(); }, CLICK, fmt(f ? T(L"Drawings fade after %.0f seconds", L"الرسم بيختفي بعد %.0f ثواني") : T(L"Let drawings fade after %.0f seconds", L"خلي الرسم يختفي بعد %.0f ثواني"), cfg.f("ink.secs", 4)));
        x += 38;
        iconbtn(id("inkundo"), {x, y, 36, 36}, 0xE7A7, [] { if (layer) layer->back(layer->undo, layer->redo); }, T(L"Undo  Ctrl+Z", L"تراجع  Ctrl+Z"), 15), x += 38;
        iconbtn(id("inkredo"), {x, y, 36, 36}, 0xE7A6, [] { if (layer) layer->back(layer->redo, layer->undo); }, T(L"Redo  Ctrl+Y", L"إعادة  Ctrl+Y"), 15), x += 38;
        iconbtn(id("inkclear"), {x, y, 36, 36}, 0xE74D, [] { if (layer) layer->clear(); }, T(L"Clear all  Del", L"امسح الكل  Del"), 15), x += 38;
        iconbtn(id("inkclose"), {x, y, 36, 36}, 0xE711, [] { ink_close(); }, T(L"Close  Esc", L"إغلاق  Esc"), 12);
    }
};
void Layer::touch() { if (bar) bar->touch(); }
static void ink_close() {
    if (!layer) return;
    Layer* l = layer;
    layer = nullptr; // first of all: destroying the window comes back here
    KillTimer(host, 212), tip_hide();
    if (l->bar) SetWindowLongPtrW(l->bar->h, GWLP_HWNDPARENT, 0), l->bar->hide(false);
    DestroyWindow(l->h);
    delete l;
}
static P2 straight(P2 a, P2 b, int kind) { // with Shift: a square, or a line along one of eight directions
    if (GetKeyState(VK_SHIFT) >= 0) return b;
    float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy), an = std::round(std::atan2(dy, dx) / .7853982f) * .7853982f, n = std::max(std::abs(dx), std::abs(dy));
    if (kind != BOX) return {a.x + len * std::cos(an), a.y + len * std::sin(an)};
    return {a.x + (dx < 0 ? -n : n), a.y + (dy < 0 ? -n : n)};
}
static LRESULT CALLBACK ink_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Layer* q = layer;
    if (!q || q->h != h) return DefWindowProcW(h, m, w, l);
    P2 f{(float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)};
    switch (m) {
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, q->tool == HAND ? IDC_ARROW : IDC_CROSS)); return TRUE;
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
        SetCapture(h);
        if (q->tool == ERASER) { q->wiping = true, q->wiped = false, q->wipe(f); return 0; }
        q->now = {q->tool, {f}, rgb(colours[q->col]), q->width(q->tool)}, q->drawing = true, q->redraw(q->now.box());
        return 0;
    case WM_MOUSEMOVE: {
        if (q->wiping) { q->wipe(f); return 0; }
        if (!q->drawing) return 0;
        auto& n = q->now;
        if (n.kind == PEN || (n.kind == MARKER && GetKeyState(VK_SHIFT) >= 0)) {
            P2 e = n.p.back();
            if (std::abs(e.x - f.x) + std::abs(e.y - f.y) < 3) return 0;
            n.p.push_back(f);
            Ink tail = n; // only the end of the line looks different now
            if (tail.p.size() > 4) tail.p.erase(tail.p.begin(), tail.p.end() - 4);
            RECT r = tail.box();
            InflateRect(&r, (int)n.w * 2, (int)n.w * 2), q->redraw(r);
            return 0;
        }
        RECT a = n.box(), b;
        n.p.resize(1), n.p.push_back(straight(n.p[0], f, n.kind)), b = n.box(), UnionRect(&a, &a, &b), q->redraw(a);
        return 0;
    }
    case WM_CAPTURECHANGED:
    case WM_LBUTTONUP: {
        bool was = q->drawing;
        q->drawing = q->wiping = false;
        if (was) {
            RECT b = q->now.box();
            if (q->now.kind >= PEN || b.right - b.left + b.bottom - b.top > 2 * (int)(q->now.kind == ARROW ? q->now.w * 8 + 16 : q->now.w + 6) + 8) q->before(), q->now.at = GetTickCount64(), q->marks.push_back(std::make_shared<Ink>(q->now));
            q->redraw(b), q->clock(), q->touch();
        }
        if (m == WM_LBUTTONUP) ReleaseCapture();
        return 0;
    }
    case WM_MOUSEWHEEL: q->size = std::clamp(q->size + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1), 0, 2), q->keep(), q->touch(); return 0;
    case WM_KEYDOWN: {
        bool ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
        static const int by_key[] = {PEN, MARKER, ARROW, BOX, ERASER, HAND};
        if (w == VK_ESCAPE) ink_close();
        else if (ctrl && w == 'Z') q->back(q->undo, q->redo);
        else if (ctrl && w == 'Y') q->back(q->redo, q->undo);
        else if (w == VK_DELETE || w == VK_BACK) q->clear();
        else if (!ctrl && w >= '1' && w <= '6') q->set_tool(by_key[w - '1']);
        return 0;
    }
#ifdef BARQ_PROF
    case WM_APP + 77: { // for tests: a picture of it
        BITMAPFILEHEADER fh{0x4d42, (DWORD)(54 + (size_t)q->w * q->hh * 4), 0, 0, 54};
        BITMAPINFOHEADER ih{40, q->w, -q->hh, 1, 32};
        write_file(data_dir() + fmt(L"\\s%lld.bmp", (long long)h), string((char*)&fh, 14) + string((char*)&ih, 40) + string((char*)q->px, (size_t)q->w * q->hh * 4));
        return 1;
    }
#endif
    case WM_DISPLAYCHANGE:
    case WM_CLOSE: ink_close(); return 0;
    case WM_DPICHANGED: return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void ink_open() { // or away again
    if (layer) return ink_close();
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = ink_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqInk";
        RegisterClassW(&c), cls = true;
    }
    POINT p;
    GetCursorPos(&p);
    HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    auto* l = new Layer;
    l->r = mi.rcMonitor, l->w = l->r.right - l->r.left, l->hh = l->r.bottom - l->r.top, l->k = dpi_of(m);
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), l->w, -l->hh, 1, 32, BI_RGB}};
    l->dc = CreateCompatibleDC(nullptr), l->bmp = CreateDIBSection(l->dc, &bi, DIB_RGB_COLORS, (void**)&l->px, nullptr, 0);
    if (!l->bmp) { delete l; return; }
    SelectObject(l->dc, l->bmp), std::fill_n(l->px, (size_t)l->w * l->hh, THIN);
    swscanf_s(cfg.s("ink.look", L"2,0,1").c_str(), L"%d,%d,%d", &l->tool, &l->col, &l->size);
    l->tool = std::clamp(l->tool, 0, (int)ERASER), l->col = std::clamp(l->col, 0, 5), l->size = std::clamp(l->size, 0, 2);
    l->h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"BarqInk", L"Barq", WS_POPUP, l->r.left, l->r.top, l->w, l->hh, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!l->h) { delete l; return; }
    layer = l;
    l->out(nullptr), ShowWindow(l->h, SW_SHOW), activate(l->h);
    auto* b = l->bar = new InkBar;
    b->create(true), SetWindowLongPtrW(b->h, GWLP_HWNDPARENT, (LONG_PTR)l->h); // always above it
    b->mon = m, b->s = std::min(l->k, l->w / (InkBar::BW + 2 * InkBar::E));
    int bw = (int)((InkBar::BW + 2 * InkBar::E) * b->s), bh = (int)((InkBar::BH + 2 * InkBar::E) * b->s);
    b->place(l->r.left + (l->w - bw) / 2, l->r.top + (int)(54 * l->k), bw, bh), b->show(true);
}
bool selftest_ink() {
    Ink box{BOX, {{100, 100}, {200, 160}}, rgb(0xff0000), 4}, pen{PEN, {{10, 10}, {60, 10}, {60, 80}}, rgb(0), 4}, dot{PEN, {{300, 300}}, rgb(0), 4};
    bool ok = box.near_({150, 101}, 6) && !box.near_({150, 130}, 6) && pen.near_({62, 50}, 6) && !pen.near_({20, 60}, 6) && dot.near_({304, 300}, 6) && !dot.near_({330, 300}, 6);
    RECT b = pen.box();
    ok &= b.left < 9 && b.top < 9 && b.right > 61 && b.bottom > 81;
    auto v = pic_pixels(220, 180, [&](Pic& p) { box.draw(p, .5f); }); // half gone
    uint32_t c = v[100 * 220 + 150];
    return ok && (c >> 24) > 120 && (c >> 24) < 136 && !v[130 * 220 + 150];
}
