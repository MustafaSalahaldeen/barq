// Tools for windows: always in front, see-through, zones to drop them into, corners of the screen that do something,
// Alt+Tab with pictures, the other screens dimmed, and one key that puts everything away.
#include "core.h"

static const UINT CA = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
static HMONITOR main_mon() { return MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY); }
static MONITORINFO info(HMONITOR m) { MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi); return mi; }
static HWND front() { // the window in use, none of ours and not the desktop
    HWND f = GetAncestor(GetForegroundWindow(), GA_ROOT);
    for (auto& w : wins) if (w.h == f) return f;
    return nullptr;
}
static wstring name_of(HWND h) { for (auto& w : wins) if (w.h == h) return app_name(w); return L""; }

// ================================================================ always in front, see-through
static vector<HWND> tops;
struct Pale { HWND h; bool had; BYTE a; };
static vector<Pale> pales;
vector<HWND> pale_windows() { vector<HWND> v; for (auto& p : pales) if (!p.had) v.push_back(p.h); return v; }
vector<HWND> top_windows() { return tops; }
bool win_on_top(HWND h) { return h && GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST; }
void win_top(HWND h) {
    if (!h) return;
    bool on = !win_on_top(h);
    if (!SetWindowPos(h, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) // it runs as administrator
        return note_say({L"", 0xE7BA, name_of(h), T(L"Windows does not let this one be changed", L"الويندوز ما بيسمح نغيّر هاي النافذة"), {0, 0, 0, 0}, true}, 3000);
    std::erase(tops, h);
    if (on) tops.push_back(h);
    mark_restore();
    note_say({L"", (wchar_t)(on ? 0xE840 : 0xE77A), name_of(h), on ? T(L"Stays in front of all others", L"بتضل فوق الكل") : T(L"Like every other window again", L"رجعت عادية"), {0, 0, 0, 0}, true}, 1800);
}
int win_pale(HWND h) { for (auto& p : pales) if (p.h == h) return p.a * 100 / 255; return 100; }
static void solid(Pale& p) {
    if (!IsWindow(p.h)) return;
    SetLayeredWindowAttributes(p.h, 0, 255, LWA_ALPHA);
    if (!p.had) SetWindowLongW(p.h, GWL_EXSTYLE, GetWindowLongW(p.h, GWL_EXSTYLE) & ~WS_EX_LAYERED), RedrawWindow(p.h, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}
void win_pale_set(HWND h, int pct) {
    if (!h) return;
    auto i = std::find_if(pales.begin(), pales.end(), [&](auto& p) { return p.h == h; });
    if (pct >= 100) { if (i != pales.end()) solid(*i), pales.erase(i), mark_restore(); return; }
    if (i == pales.end()) {
        LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
        COLORREF k;
        BYTE a;
        DWORD f = 0;
        if (ex & WS_EX_LAYERED && (!GetLayeredWindowAttributes(h, &k, &a, &f) || f & LWA_COLORKEY)) return; // paints itself see-through already
        auto g = glass_windows();
        if (std::find(g.begin(), g.end(), h) != g.end()) return note_say({L"", 0xE7BA, name_of(h), T(L"It has glass behind it already", L"عليها زجاج أصلاً"), {0, 0, 0, 0}, true}, 2600);
        SetLastError(0);
        if (!(ex & WS_EX_LAYERED) && !SetWindowLongW(h, GWL_EXSTYLE, ex | WS_EX_LAYERED) && GetLastError())
            return note_say({L"", 0xE7BA, name_of(h), T(L"Windows does not let this one be changed", L"الويندوز ما بيسمح نغيّر هاي النافذة"), {0, 0, 0, 0}, true}, 3000);
        pales.push_back({h, (ex & WS_EX_LAYERED) != 0, 255}), i = pales.end() - 1, mark_restore();
    }
    i->a = (BYTE)(255 * std::clamp(pct, 20, 99) / 100);
    SetLayeredWindowAttributes(h, 0, i->a, LWA_ALPHA);
}
static void pale_step() { // each press a little further, then back
    HWND h = front();
    int a = win_pale(h);
    win_pale_set(h, a > 90 ? 85 : a > 75 ? 70 : a > 60 ? 50 : 100);
}

// ================================================================ zones
struct Zone { float x, y, w, h; }; // percent of the free part of the screen
vector<Zone> zones_read(const wstring& s) {
    vector<Zone> v;
    for (auto& p : split(s, L';')) {
        auto f = split(p, L',');
        if (f.size() != 4) continue;
        Zone z{(float)_wtof(f[0].c_str()), (float)_wtof(f[1].c_str()), (float)_wtof(f[2].c_str()), (float)_wtof(f[3].c_str())};
        if (z.x >= 0 && z.y >= 0 && z.w >= 5 && z.h >= 5 && z.x + z.w <= 100.5f && z.y + z.h <= 100.5f && v.size() < 24) v.push_back(z);
    }
    return v;
}
wstring zones_text(const vector<Zone>& v) {
    wstring o;
    for (auto& z : v) o += (o.empty() ? L"" : L";") + fmt(L"%g,%g,%g,%g", z.x, z.y, z.w, z.h);
    return o;
}
const vector<ZoneSet>& zone_sets(bool tall) {
    static const vector<ZoneSet> wide{{L"three", L"0,0,33.3,100;33.3,0,33.4,100;66.7,0,33.3,100"}, {L"middle", L"0,0,25,100;25,0,50,100;75,0,25,100"}, {L"side", L"0,0,65,100;65,0,35,50;65,50,35,50"},
        {L"four", L"0,0,50,50;50,0,50,50;0,50,50,50;50,50,50,50"}, {L"two", L"0,0,50,100;50,0,50,100"}, {L"six", L"0,0,33.3,50;33.3,0,33.4,50;66.7,0,33.3,50;0,50,33.3,50;33.3,50,33.4,50;66.7,50,33.3,50"}};
    static const vector<ZoneSet> up{{L"three", L"0,0,100,33.3;0,33.3,100,33.4;0,66.7,100,33.3"}, {L"middle", L"0,0,100,25;0,25,100,50;0,75,100,25"}, {L"side", L"0,0,100,60;0,60,50,40;50,60,50,40"},
        {L"four", L"0,0,50,50;50,0,50,50;0,50,50,50;50,50,50,50"}, {L"two", L"0,0,100,50;0,50,100,50"}, {L"six", L"0,0,50,33.3;50,0,50,33.3;0,33.3,50,33.4;50,33.3,50,33.4;0,66.7,50,33.3;50,66.7,50,33.3"}};
    return tall ? up : wide;
}
wstring zones_now(bool tall) {
    wstring k = cfg.s(tall ? "zones.tall" : "zones.wide", tall ? L"two" : L"middle");
    if (k == L"own") { wstring o = cfg.s(tall ? "zones.tall.own" : "zones.wide.own", L""); return zones_read(o).empty() ? L"0,0,100,100" : o; }
    for (auto& z : zone_sets(tall)) if (k == z.id) return z.v;
    return zone_sets(tall)[0].v;
}
wstring zones_split(const wstring& s, float px, float py, bool across) { // the zone at this point becomes two
    auto v = zones_read(s);
    for (size_t i = 0; i < v.size(); ++i) {
        Zone a = v[i];
        if (px < a.x || py < a.y || px >= a.x + a.w || py >= a.y + a.h) continue;
        float& from = across ? a.y : a.x;
        float& len = across ? a.h : a.w;
        float cut = std::round((across ? py : px) / 5) * 5 - from; // lines meet each other this way
        if (len < 20 || v.size() >= 24) return s;
        cut = std::clamp(cut, 10.f, len - 10);
        Zone b = a;
        (across ? b.y : b.x) = from + cut, (across ? b.h : b.w) = len - cut, len = cut;
        v[i] = a, v.insert(v.begin() + i + 1, b);
        return zones_text(v);
    }
    return s;
}
static RECT zone_rect(const Zone& z, const RECT& r, int gap) {
    float w = (float)(r.right - r.left), h = (float)(r.bottom - r.top);
    auto edge = [&](float at, float len, int from) { return from + (int)std::round(at / 100 * len); };
    RECT o{edge(z.x, w, r.left), edge(z.y, h, r.top), edge(z.x + z.w, w, r.left), edge(z.y + z.h, h, r.top)};
    InflateRect(&o, -gap / 2, -gap / 2);
    return o;
}
struct Zones : Surface {
    vector<Zone> v;
    int at = -1;
    void set(HMONITOR m) {
        auto mi = info(m);
        RECT& r = mi.rcWork;
        mon = m, s = dpi_of(m), v = zones_read(zones_now(r.bottom - r.top > r.right - r.left));
        place(r.left, r.top, r.right - r.left, r.bottom - r.top), touch();
    }
    int find(POINT p) const {
        for (int i = 0; i < (int)v.size(); ++i) { RECT r = zone_rect(v[i], {px, py, px + pw, py + ph}, 0); if (PtInRect(&r, p)) return i; }
        return -1;
    }
    void paint() override {
        int gap = (int)(cfg.f("zones.gap", 8) * s);
        for (int i = 0; i < (int)v.size(); ++i) {
            RECT r = zone_rect(v[i], {0, 0, pw, ph}, gap);
            Rc q{r.left / s, r.top / s, (r.right - r.left) / s, (r.bottom - r.top) / s};
            q = q.in(2);
            bool on = i == at;
            fill(q, 14 * th.radius, on ? fade(th.accent, .42f) : rgb(0x101218, .34f)), stroke(q, 14 * th.radius, on ? th.accent : rgb(0xffffff, .35f), on ? 2.5f : 1.2f);
        }
    }
};
static Zones* zones = nullptr;
static HWND dragged = nullptr;
static SIZE drag_size;
static void zones_away() { if (zones) zones->hide(), zones->dead = true, zones = nullptr; }
static bool zones_key() { return GetAsyncKeyState(cfg.s("zones.key", L"shift") == L"ctrl" ? VK_CONTROL : VK_SHIFT) < 0; }
static void CALLBACK drag_step(HWND h, UINT, UINT_PTR t, DWORD) {
    RECT r;
    if (!dragged || !GetWindowRect(dragged, &r)) { KillTimer(h, t), zones_away(); return; }
    static bool resizing = false;
    POINT p;
    GetCursorPos(&p);
    if (!zones) resizing = false;
    if (!zones_key() || resizing) return zones_away();
    if (!zones && drag_size.cx && (r.right - r.left != drag_size.cx || r.bottom - r.top != drag_size.cy) && !IsZoomed(dragged)) { drag_size = {}; return; } // its size changed: once is the way out of "maximised"
    HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    if (!zones) zones = new Zones, zones->through = true, zones->create(true);
    if (zones->mon != m || !zones->shown) zones->set(m), zones->show();
    int at = zones->find(p);
    if (at != zones->at) zones->at = at, zones->touch();
}
void win_into(HWND h, RECT to) { // the frame that is seen, not the invisible rim around it
    if (IsZoomed(h) || IsIconic(h)) ShowWindow(h, SW_RESTORE);
    for (int n = 0; n < 2; ++n) { // on another screen the rim may have another width
        RECT w, f;
        GetWindowRect(h, &w);
        if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &f, sizeof f))) f = w;
        SetWindowPos(h, nullptr, to.left - (f.left - w.left), to.top - (f.top - w.top), to.right - to.left + (f.left - w.left) + (w.right - f.right), to.bottom - to.top + (f.top - w.top) + (w.bottom - f.bottom), SWP_NOZORDER | SWP_NOACTIVATE);
    }
}
static void CALLBACK drag_event(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG, DWORD, DWORD) {
    if (obj != OBJID_WINDOW) return;
    if (ev == EVENT_SYSTEM_MOVESIZESTART) {
        RECT r{};
        GetWindowRect(h, &r);
        dragged = h, drag_size = {r.right - r.left, r.bottom - r.top};
        SetTimer(host, 130, 40, drag_step); // only while a window is being moved
        return;
    }
    KillTimer(host, 130);
    if (zones && zones->at >= 0 && dragged == h && zones_key()) {
        RECT to = zone_rect(zones->v[zones->at], {zones->px, zones->py, zones->px + zones->pw, zones->py + zones->ph}, (int)(cfg.f("zones.gap", 8) * zones->s));
        ui([h, to] { win_into(h, to); });
    }
    dragged = nullptr, zones_away();
}

// ================================================================ corners of the screen
const char* const corner_keys[4] = {"corner.tl", "corner.tr", "corner.bl", "corner.br"};
static void do_corner(const wstring& k);
struct Corner : Surface {
    int which = 0;
    bool fired = false;
    void paint() override { fill({0, 0, W(), H()}, 0, rgb(0, 1.2f / 255)); hit(id("c"), {0, 0, W(), H()}, [this](const Ev&) { // a click there was meant for what is below
        hide();
        INPUT i[2]{};
        i[0].type = i[1].type = INPUT_MOUSE, i[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN, i[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, i, sizeof *i);
        SetTimer(host, 132, 700, [](HWND h, UINT, UINT_PTR t, DWORD) { KillTimer(h, t); for (auto* s : surfaces) if (auto* c = dynamic_cast<Corner*>(s)) c->fired = true, c->show(); });
    }); }
    LRESULT message(UINT m, WPARAM, LPARAM, bool&) override {
        if (m == WM_MOUSEMOVE && !fired) fired = true, SetTimer(host, 131, 160, [](HWND h, UINT, UINT_PTR t, DWORD) { // passing by does not count
            KillTimer(h, t);
            POINT p;
            GetCursorPos(&p);
            for (auto* s : surfaces) if (auto* c = dynamic_cast<Corner*>(s)) {
                if (p.x < c->px || p.y < c->py || p.x >= c->px + c->pw || p.y >= c->py + c->ph) { c->fired = false; continue; }
                if (GetAsyncKeyState(VK_LBUTTON) >= 0 && !full_screen(c->mon) && !play.on) do_corner(cfg.s(corner_keys[c->which], L"none"));
                return;
            }
        });
        return 0;
    }
    void left() override { fired = false; }
};
static void corners_build() {
    for (auto* s : surfaces) if (auto* c = dynamic_cast<Corner*>(s)) c->hide(), c->dead = true;
    if (demo) return;
    HMONITOR m = main_mon();
    RECT r = info(m).rcMonitor;
    for (int i = 0; i < 4; ++i) {
        if (cfg.s(corner_keys[i], L"none") == L"none") continue;
        auto* c = new Corner;
        c->which = i, c->mon = m, c->create(true);
        c->place(i % 2 ? r.right - 2 : r.left, i < 2 ? r.top : r.bottom - 2, 2, 2), c->show();
    }
}

// ================================================================ Alt+Tab
struct Tabs : Surface {
    struct T_ { HWND h; Rc r; HTHUMBNAIL t = nullptr; };
    vector<T_> v;
    int at = 0;
    bool stay = false; // opened with the mouse
    static constexpr float HEAD = 32, PAD = 14;
    Tabs() { focusable = true, rtl = ar; }
    void closed() override { for (auto& t : v) if (t.t) DwmUnregisterThumbnail(t.t); v.clear(), dead = true; }
    bool open(HMONITOR m) {
        wins_refresh();
        vector<HWND> z;
        EnumWindows([](HWND h, LPARAM l) -> BOOL { for (auto& w : wins) if (w.h == h) ((vector<HWND>*)l)->push_back(h); return TRUE; }, (LPARAM)&z); // the last used first
        std::stable_partition(z.begin(), z.end(), [](HWND h) { return !IsIconic(h); });
        if (z.size() > 24) z.resize(24);
        if (z.empty()) return false;
        mon = m, s = dpi_of(m);
        RECT r = info(m).rcMonitor;
        float sw = (r.right - r.left) / s, sh = (r.bottom - r.top) / s;
        // The biggest pictures with which everything fits
        float th_ = 190;
        vector<float> ws(z.size());
        float wide = 0, high = 0;
        vector<Rc> rc(z.size());
        for (; th_ > 50; th_ -= 10) {
            for (size_t i = 0; i < z.size(); ++i) {
                RECT q{0, 0, 16, 9};
                WINDOWPLACEMENT p{sizeof p};
                if (IsIconic(z[i]) ? GetWindowPlacement(z[i], &p) : GetWindowRect(z[i], &q)) if (IsIconic(z[i])) q = p.rcNormalPosition;
                ws[i] = std::clamp(th_ * (q.right - q.left) / std::max(1.f, (float)(q.bottom - q.top)), th_ * .62f, th_ * 1.9f);
            }
            float x = 0, y = 0, most = sw * .88f - 2 * PAD - 20;
            wide = 0;
            size_t from = 0;
            auto done = [&](size_t to_) { wide = std::max(wide, x - 10); for (size_t k = from; k < to_; ++k) rc[k].w = x - 10; from = to_; };
            for (size_t i = 0; i < z.size(); ++i) {
                if (x && x + ws[i] > most) done(i), x = 0, y += th_ + HEAD + 10;
                rc[i] = {x, y, 0, th_ + HEAD}, x += ws[i] + 10;
            }
            done(z.size()), high = y + th_ + HEAD;
            if (high < sh * .8f) break;
        }
        int W_ = (int)((wide + 2 * PAD + 20) * s), H_ = (int)((high + 2 * PAD + 20) * s);
        place((r.left + r.right - W_) / 2, (r.top + r.bottom - H_) / 2, W_, H_), show(false);
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        for (size_t i = 0; i < z.size(); ++i) {
            Rc q{PAD + 10 + (wide - rc[i].w) / 2 + rc[i].x, PAD + 10 + rc[i].y, ws[i], rc[i].h}; // each line in the middle
            T_ t{z[i], q};
            if (!IsIconic(z[i]) && !lock_hides(z[i]) && SUCCEEDED(DwmRegisterThumbnail(h, z[i], &t.t))) {
                SIZE k{1, 1};
                DwmQueryThumbnailSourceSize(t.t, &k);
                Rc b{q.x + 6, q.y + HEAD, q.w - 12, q.h - HEAD - 6};
                float f = std::min(b.w / std::max(1L, k.cx), b.h / std::max(1L, k.cy)), w_ = k.cx * f, h__ = k.cy * f, X = b.x + (b.w - w_) / 2, Y = b.y + (b.h - h__) / 2;
                if (rtl) X = W() - X - w_;
                DWM_THUMBNAIL_PROPERTIES p{DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION};
                p.fVisible = TRUE, p.rcDestination = {(int)(X * s), (int)(Y * s), (int)((X + w_) * s), (int)((Y + h__) * s)};
                DwmUpdateThumbnailProperties(t.t, &p);
            }
            v.push_back(t);
        }
        return true;
    }
    void go(int d) { if (!v.empty()) at = (at + d + (int)v.size()) % (int)v.size(), touch(); }
    void take() { HWND w = at < (int)v.size() ? v[at].h : nullptr; hide(); if (w) activate(w); }
    bool key(WPARAM k) override {
        if (k == VK_ESCAPE) return hide(), true;
        if (k == VK_RETURN || k == VK_SPACE) return take(), true;
        if (k == VK_TAB) return go(GetKeyState(VK_SHIFT) < 0 ? -1 : 1), true;
        if (k == VK_LEFT || k == VK_RIGHT) return go((k == VK_RIGHT) != rtl ? 1 : -1), true;
        if (k == VK_UP || k == VK_DOWN) return line_(k == VK_DOWN), true;
        return false;
    }
    void line_(bool down) { // the nearest one in the next line
        if (at >= (int)v.size()) return;
        Rc a = v[at].r;
        int best = -1;
        float d = 1e9f;
        for (int i = 0; i < (int)v.size(); ++i) {
            float dy = (v[i].r.y - a.y) * (down ? 1 : -1);
            if (dy > 1 && dy * 10 + std::abs(v[i].r.cx() - a.cx()) < d) d = dy * 10 + std::abs(v[i].r.cx() - a.cx()), best = i;
        }
        if (best >= 0) at = best, touch();
    }
    LRESULT message(UINT m, WPARAM w, LPARAM, bool&) override {
        if (m == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE && stay) ui([this] { if (tabs == this) hide(); });
        return 0;
    }
    static Tabs* tabs;
    void paint() override {
        Rc back = Rc{0, 0, W(), H()}.in(10);
        glass(back, 22 * th.radius, .35f), hit(id("tb"), back, nullptr);
        for (int i = 0; i < (int)v.size(); ++i) {
            auto& t = v[i];
            const Win* w = nullptr;
            for (auto& x : wins) if (x.h == t.h) w = &x;
            uint64_t k = id("tw", i), kx = id("tx", i);
            float o = std::max(hov(k), hov(kx));
            fill(t.r, 14 * th.radius, i == at ? fade(th.accent, .34f) : mix(th.fill, th.fill2, o));
            if (i == at) stroke(t.r, 14 * th.radius, th.accent, 2);
            hit(k, t.r, [this, i](const Ev& e) { if (e.kind == MCLICK) PostMessageW(v[i].h, WM_CLOSE, 0, 0), hide(); else at = i, take(); }, CLICK | MCLICK);
            if (!w) continue;
            auto* p = icon(w->path);
            if (p) img(p, {t.r.x + 9, t.r.y + 7, 18, 18});
            text(w->title, {t.r.x + 33, t.r.y, t.r.w - 64, HEAD}, 12.5f, th.text, LEFT, i == at ? 650 : 500);
            if (o > .3f || i == at) iconbtn(kx, {t.r.r() - 29, t.r.y + 4, 24, 24}, 0xE711, [this, h_ = t.h] { PostMessageW(h_, WM_CLOSE, 0, 0), hide(); }, L"", 10);
            if (!t.t && p) img(p, {t.r.cx() - 24, t.r.cy() - 12, 48, 48}, 0, .8f);
        }
    }
};
Tabs* Tabs::tabs = nullptr;
static void tabs_open(bool stay) {
    if (Tabs::tabs) return;
    POINT p;
    GetCursorPos(&p);
    HWND f = GetForegroundWindow();
    auto* t = new Tabs;
    t->stay = stay, t->create(true);
    if (!t->open(stay || !f ? MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST) : MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST))) { t->dead = true; return; }
    Tabs::tabs = t;
    if (stay) activate(t->h);
}
void tabs_key(int what) { // from the hook: 3 forward, 4 backward, 5 let go, 6 never mind, 7..10 the arrows
    auto*& t = Tabs::tabs;
    if (t && (t->dead || !t->shown)) t = nullptr;
    if (what == 3 || what == 4) {
        if (!t) { tabs_open(false); if (!t) return; t->at = 0; if (!front()) return t->touch(); } // from the desktop the first one is the next one
        t->go(what == 3 ? 1 : -1);
    } else if (t) {
        if (what == 5) t->take(), t = nullptr;
        else if (what == 6) t->hide(), t = nullptr;
        else t->key(what == 7 ? VK_LEFT : what == 8 ? VK_RIGHT : what == 9 ? VK_UP : VK_DOWN);
    }
}

// ================================================================ the other screens, dimmed
// A black window without a picture of its own: it costs no memory.
static std::map<HMONITOR, HWND> dims;
static void dims_away() { for (auto& d : dims) DestroyWindow(d.second); dims.clear(); }
void dim_sync() {
    if (!cfg.b("dim.on", false) || demo) { if (!dims.empty()) dims_away(); return; }
    static ATOM cls = 0;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT { return m == WM_NCHITTEST ? HTTRANSPARENT : DefWindowProcW(h, m, w, l); };
        c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqDim", c.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
        cls = RegisterClassW(&c);
    }
    static HMONITOR used = nullptr;
    if (HWND f = GetForegroundWindow()) {
        wchar_t c[32]{};
        GetClassNameW(f, c, 32);
        if (wcsncmp(c, L"Barq", 4) || !used) used = MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST);
    }
    vector<HMONITOR> ms;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM l) -> BOOL { ((vector<HMONITOR>*)l)->push_back(m); return TRUE; }, (LPARAM)&ms);
    std::erase_if(dims, [&](auto& d) { bool gone = std::find(ms.begin(), ms.end(), d.first) == ms.end(); if (gone) DestroyWindow(d.second); return gone; });
    for (HMONITOR m : ms) {
        HWND& h = dims[m];
        RECT r = info(m).rcMonitor;
        if (!h) h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, L"BarqDim", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        SetLayeredWindowAttributes(h, 0, (BYTE)(255 * std::clamp(cfg.f("dim.much", .6f), .1f, .95f)), LWA_ALPHA);
        if (m == used) ShowWindow(h, SW_HIDE);
        else SetWindowPos(h, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}

// ================================================================ everything away
static vector<HWND> away;
static bool was_loud = false;
void hide_all() {
    if (!away.empty() && std::any_of(away.begin(), away.end(), [](HWND h) { return IsWindow(h) && IsIconic(h); })) {
        for (size_t i = away.size(); i-- > 0;) if (IsWindow(away[i]) && IsIconic(away[i])) ShowWindowAsync(away[i], SW_SHOWNOACTIVATE); // the last one ends in front
        if (was_loud) set_mute(false);
        if (IsWindow(away[0])) activate(away[0]);
        away.clear(), was_loud = false;
        return;
    }
    away.clear();
    EnumWindows([](HWND h, LPARAM) -> BOOL { for (auto& w : wins) if (w.h == h && !IsIconic(h)) away.push_back(h); return TRUE; }, 0);
    panels_close();
    for (HWND h : away) ShowWindowAsync(h, SW_SHOWMINNOACTIVE);
    was_loud = cfg.b("hide.mute", true) && !sound.mute;
    if (was_loud) set_mute(true);
    if (cfg.b("hide.pause", true)) media_pause();
}

// ================================================================ all of it
static void do_corner(const wstring& k) {
    if (k == L"desktop") send_keys({VK_LWIN, 'D'});
    else if (k == L"windows") tabs_open(true);
    else if (k == L"lock") power(0);
    else if (k == L"calm") calm_start();
    else if (k == L"hide") hide_all();
    else if (k != L"none") panel_toggle_key(k.c_str());
}
void wintools_key(int n) {
    if (n == 140) win_top(front());
    if (n == 141) pale_step();
    if (n == 142) hide_all();
    if (n == 143) cfg.set("dim.on", !cfg.b("dim.on", false));
}
void wintools_sync() { // after a start and after a change in the settings
    static HWINEVENTHOOK hook = nullptr;
    bool z = cfg.b("zones.on", true) && !demo;
    if (z && !hook) hook = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, drag_event, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    if (!z && hook) UnhookWinEvent(hook), hook = nullptr;
    const struct { int id; const char* k; bool def; UINT key; } ks[] = {{140, "top.key", true, 'P'}, {141, "top.key", true, 'L'}, {142, "hide.key", true, 'H'}, {143, "dim.key", true, 'D'}};
    for (auto& k : ks) { UnregisterHotKey(host, k.id); if (cfg.b(k.k, k.def)) RegisterHotKey(host, k.id, CA, k.key); }
    corners_build(), dim_sync();
}
void wintools_windows() { // windows came, went or changed places
    size_t n = tops.size() + pales.size();
    std::erase_if(tops, [](HWND h) { return !win_on_top(h); }), std::erase_if(pales, [](auto& p) { return !IsWindow(p.h); });
    if (n != tops.size() + pales.size()) mark_restore();
    dim_sync();
}
void wintools_end() {
    dims_away();
    for (auto& p : pales) solid(p);
    for (HWND h : tops) SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    pales.clear(), tops.clear(), mark_restore();
    if (was_loud) set_mute(false);
}
bool selftest_wintools() {
    bool ok = true;
    for (int t = 0; t < 2; ++t) for (auto& z : zone_sets(t)) { // no hole and nothing twice
        float a = 0;
        for (auto& q : zones_read(z.v)) a += q.w * q.h;
        ok &= std::abs(a - 10000) < 1;
    }
    wstring s = zones_split(L"0,0,100,100", 31, 50, false);
    ok &= s == L"0,0,30,100;30,0,70,100";
    s = zones_split(s, 60, 48, true);
    ok &= s == L"0,0,30,100;30,0,70,50;30,50,70,50" && zones_split(s, 400, 1, true) == s;
    RECT a = zone_rect({0, 0, 33.3f, 100}, {-1440, 119, 0, 1019}, 0), b = zone_rect({33.3f, 0, 33.4f, 100}, {-1440, 119, 0, 1019}, 0);
    return ok && a.right == b.left && a.left == -1440 && a.bottom == 1019;
}
#ifdef BARQ_PROF
void test_wintools(int l) {
    if (l == 0) tabs_open(false);
    if (l == 1) tabs_key(3);
    if (l == 2) tabs_key(6);
    if (l == 3) { zones_away(), zones = new Zones, zones->through = true, zones->create(true), zones->set(main_mon()), zones->at = 1, zones->show(); }
    if (l == 4) zones_away();
    if (l == 5 && !wins.empty()) { auto mi = info(main_mon()); win_into(wins[0].h, zone_rect(zones_read(zones_now(false))[1], mi.rcWork, 8)); }
    if (l == 6 && !wins.empty()) win_top(wins[0].h), win_pale_set(wins[0].h, 70);
    if (l == 7) hide_all();
    if (l == 8) tabs_key(5);
}
#endif
