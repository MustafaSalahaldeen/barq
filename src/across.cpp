// The mouse from one screen to the next at the same real height. Windows only knows pixels: between screens of
// different size the pointer jumps up or down. Here every screen has its place on the desk in millimetres.
// A hook of the mouse on a thread of its own looks at each move, but does something only where one leaves its screen.
#include "core.h"
#include <thread>
#include <atomic>

namespace {
struct Scr {
    RECT r;                                // pixels, as Windows has it
    double x = 0, y = 0, w = 0, h = 0;     // millimetres, on the desk
    string id;
    wstring name;
    bool guess = false;                    // it does not say how large it is
    double px() const { return w / (r.right - r.left); }
    double py() const { return h / (r.bottom - r.top); }
};
using Desk = vector<Scr>;
enum { LEFT_ = 0, RIGHT_, UP_, DOWN_ };
}
static bool inside(const RECT& r, POINT p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }
static int screen_at(const Desk& d, POINT p) { for (size_t i = 0; i < d.size(); ++i) if (inside(d[i].r, p)) return (int)i; return -1; }

// ---------------------------------------------------------------- sums, without any mouse
static bool touches(const RECT& a, const RECT& b, int side) { // b lies at this side of a, edge to edge
    bool tall = b.top < a.bottom && b.bottom > a.top, wide_ = b.left < a.right && b.right > a.left;
    return side == LEFT_ ? tall && b.right == a.left : side == RIGHT_ ? tall && b.left == a.right : side == UP_ ? wide_ && b.bottom == a.top : wide_ && b.top == a.bottom;
}
// Whom one meets when leaving a at this side, so far along the edge (mm). -1: nobody is there.
static int neighbour(const Desk& d, int a, int side, double at, bool slide) {
    int in = -1, low = -1, high = -1;
    double deep = -1, dl = 1e9, dh = 1e9;
    for (int i = 0; i < (int)d.size(); ++i) {
        if (i == a || !touches(d[a].r, d[i].r, side)) continue;
        double from = side < UP_ ? d[i].y : d[i].x, to = from + (side < UP_ ? d[i].h : d[i].w);
        if (at >= from && at < to) { double m = std::min(at - from, to - at); if (m > deep) deep = m, in = i; }
        else if (at < from) { if (from - at < dh) dh = from - at, high = i; }
        else if (at - to < dl) dl = at - to, low = i;
    }
    if (in >= 0) return in;
    if (low >= 0 && high >= 0) return dl < dh ? low : high; // only the frames of the two lie between them
    return !slide ? -1 : low >= 0 ? low : high;
}
static int cell(double mm, double from, double size, int n) { return (int)std::clamp(std::floor((mm - from) / size + 1e-7), 0., n - 1.); }
// The pointer wants from "was" on screen a to a place outside of it. True: it has to go to "out" instead of what Windows would do.
static bool step(const Desk& d, int a, POINT was, POINT to, bool slide, POINT& out) {
    const Scr& A = d[a];
    double x0 = was.x + .5, y0 = was.y + .5, x1 = to.x + .5, y1 = to.y + .5; // the middle of the pixel
    struct { double t; int side; } e[2];
    int n = 0;
    if (to.x < A.r.left) e[n++] = {(x0 - A.r.left) / (x0 - x1), LEFT_};
    else if (to.x >= A.r.right) e[n++] = {(A.r.right - x0) / (x1 - x0), RIGHT_};
    if (to.y < A.r.top) e[n++] = {(y0 - A.r.top) / (y0 - y1), UP_};
    else if (to.y >= A.r.bottom) e[n++] = {(A.r.bottom - y0) / (y1 - y0), DOWN_};
    if (n == 2 && e[1].t < e[0].t) std::swap(e[0], e[1]); // the edge it meets first
    bool alone = true;
    for (int i = 0; i < n; ++i) {
        bool flat = e[i].side < UP_;
        double at = flat ? std::clamp(y0 + e[i].t * (y1 - y0), (double)A.r.top, A.r.bottom - .5) : std::clamp(x0 + e[i].t * (x1 - x0), (double)A.r.left, A.r.right - .5);
        int b = neighbour(d, a, e[i].side, flat ? A.y + (at - A.r.top) * A.py() : A.x + (at - A.r.left) * A.px(), slide);
        if (b >= 0) {
            const Scr& B = d[b];
            double my_ = A.y + (y1 - A.r.top) * A.py(), mx_ = A.x + (x1 - A.r.left) * A.px();
            // how far beyond the edge; the frames between the two are skipped
            double over = e[i].side == LEFT_ ? (A.r.left - x1) * A.px() : e[i].side == RIGHT_ ? (x1 - A.r.right) * A.px() : e[i].side == UP_ ? (A.r.top - y1) * A.py() : (y1 - A.r.bottom) * A.py();
            int W_ = B.r.right - B.r.left, H_ = B.r.bottom - B.r.top;
            if (flat) { int c = cell(over, 0, B.px(), W_); out = {e[i].side == RIGHT_ ? B.r.left + c : B.r.right - 1 - c, B.r.top + cell(my_, B.y, B.py(), H_)}; }
            else { int c = cell(over, 0, B.py(), H_); out = {B.r.left + cell(mx_, B.x, B.px(), W_), e[i].side == DOWN_ ? B.r.top + c : B.r.bottom - 1 - c}; }
            return out.x != to.x || out.y != to.y;
        }
        for (auto& s : d) alone &= e[i].side == LEFT_ ? s.r.left >= A.r.left : e[i].side == RIGHT_ ? s.r.right <= A.r.right : e[i].side == UP_ ? s.r.top >= A.r.top : s.r.bottom <= A.r.bottom;
    }
    if (alone) return false; // the outer edge: Windows stops it there itself
    out = {std::clamp(to.x, A.r.left, A.r.right - 1), std::clamp(to.y, A.r.top, A.r.bottom - 1)};
    return true;
}

// Where the screens probably stand: edge to edge as in the settings of Windows, and in the middle of the edge that two
// of them share the heights agree. That is what one aims for there; the differences grow towards the ends.
static void lay_out(Desk& d) {
    if (d.empty()) return;
    vector<int> q;
    vector<bool> done(d.size());
    for (size_t i = 0; i < d.size(); ++i) if (!d[i].r.left && !d[i].r.top) { q.push_back((int)i); break; }
    if (q.empty()) q.push_back(0);
    d[q[0]].x = d[q[0]].y = 0, done[q[0]] = true;
    auto put = [&](int a, int b, int side) {
        auto &A = d[a], &B = d[b];
        double y = (std::max(A.r.top, B.r.top) + std::min(A.r.bottom, B.r.bottom)) / 2., x = (std::max(A.r.left, B.r.left) + std::min(A.r.right, B.r.right)) / 2.;
        if (side < UP_) B.y = A.y + (y - A.r.top) * A.py() - (y - B.r.top) * B.py(), B.x = side == LEFT_ ? A.x - B.w : A.x + A.w;
        else B.x = A.x + (x - A.r.left) * A.px() - (x - B.r.left) * B.px(), B.y = side == UP_ ? A.y - B.h : A.y + A.h;
        done[b] = true, q.push_back(b);
    };
    for (size_t n = 0; n < q.size(); ++n)
        for (int b = 0; b < (int)d.size(); ++b)
            for (int s = 0; s < 4 && !done[b]; ++s) if (touches(d[q[n]].r, d[b].r, s)) put(q[n], b, s);
    for (size_t b = 0; b < d.size(); ++b) if (!done[b]) { // it only touches a corner: nobody can go there anyway
        auto& A = d[q[0]];
        d[b].x = A.x + (d[b].r.left - A.r.left) * A.px(), d[b].y = A.y + (d[b].r.top - A.r.top) * A.py();
    }
    for (int n = 0; n < 20; ++n) // two at the same edge must not lie on top of each other
        for (size_t a = 0; a < d.size(); ++a) for (size_t b = 0; b < d.size(); ++b) {
            auto &A = d[a], &B = d[b];
            if (a == b || (int)a == q[0] || (int)b == q[0]) continue;
            if (double o = A.y + A.h - B.y; touches(A.r, B.r, DOWN_) && o > 1e-6 && A.x < B.x + B.w - 1 && B.x < A.x + A.w - 1) A.y -= o / 2, B.y += o / 2;
            if (double o = A.x + A.w - B.x; touches(A.r, B.r, RIGHT_) && o > 1e-6 && A.y < B.y + B.h - 1 && B.y < A.y + A.h - 1) A.x -= o / 2, B.x += o / 2;
        }
}

// By eye: the heights t1 and t2 on the desk are seen in the rows r1 and r2 of this screen. Its place and its size follow.
static bool match(Scr& b, double t1, double t2, int r1, int r2) {
    if (r2 - r1 < 20 || t2 - t1 < 10) return false;
    double k = (t2 - t1) / (r2 - r1), was = b.py();
    if (k < was * .5 || k > was * 2) return false; // somebody has only begun to drag
    b.w *= k / was, b.h = k * (b.r.bottom - b.r.top), b.y = t1 - (r1 + .5 - b.r.top) * k;
    return true;
}

// ---------------------------------------------------------------- how large they are
static bool edid_size(const BYTE* e, size_t n, double& w, double& h, wstring& name) { // what the screen says about itself
    static const BYTE head[8] = {0, 255, 255, 255, 255, 255, 255, 0};
    if (n < 128 || memcmp(e, head, 8)) return false;
    double cw = e[21] * 10., ch = e[22] * 10.;
    for (int at = 54; at < 126; at += 18) {
        const BYTE* b = e + at;
        if (!b[0] && !b[1] && b[3] == 0xFC) for (int i = 5; i < 18 && b[i] != 10; ++i) name += (wchar_t)(b[i] < 32 || b[i] > 126 ? L' ' : b[i]);
    }
    name = trim(name);
    if (!e[21] || !e[22]) cw = ch = 0; // a projector, or no size but a shape
    w = cw, h = ch;
    if (const BYTE* b = e + 54; b[0] || b[1]) { // to the millimetre, where it fits to the rounded one: some fill in nonsense
        double mw = b[12] | (b[14] & 0xf0) << 4, mh = b[13] | (b[14] & 15) << 8;
        if (mw > 0 && mh > 0 && std::abs(mw - cw) <= 12 && std::abs(mh - ch) <= 12) w = mw, h = mh;
    }
    return w > 0 && h > 0;
}
static Desk screens_now() {
    Desk d;
#ifdef BARQ_PROF
    for (auto& s : split(cfg.s("mouse.fake"), L';')) { // for tests: left, top, right, bottom, mm, mm
        auto f = split(s, L',');
        if (f.size() == 6) d.push_back({{_wtoi(f[0].c_str()), _wtoi(f[1].c_str()), _wtoi(f[2].c_str()), _wtoi(f[3].c_str())}, 0, 0, _wtof(f[4].c_str()), _wtof(f[5].c_str()), "fake" + std::to_string(d.size()), fmt(L"Screen %d", (int)d.size() + 1)});
    }
    if (!d.empty()) return d;
#endif
    for (HMONITOR m : screens_all()) {
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof mi;
        if (!GetMonitorInfoW(m, &mi)) continue;
        Scr s{mi.rcMonitor};
        DISPLAY_DEVICEW dd{sizeof dd};
        wstring who;
        bool known = false;
        if (EnumDisplayDevicesW(mi.szDevice, 0, &dd, EDD_GET_DEVICE_INTERFACE_NAME)) who = dd.DeviceID; // \\?\DISPLAY#GSM4B6F#5&2c...&UID28932#{...}
        if (auto p = split(who, L'#'); p.size() >= 3) {
            BYTE e[512];
            DWORD n = sizeof e;
            wstring key = L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY\\" + p[1] + L"\\" + p[2] + L"\\Device Parameters";
            LONG r = RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"EDID", RRF_RT_REG_BINARY, nullptr, e, &n);
            known = !r && edid_size(e, n, s.w, s.h, s.name);
            who = p[1] + L"#" + p[2];
        }
        if (who.empty()) who = mi.szDevice;
        s.id = utf8(fmt(L"%08x", (unsigned)idw("mon", lower(who))));
        if (s.name.empty()) { wstring t = mi.szDevice; s.name = T(L"Screen ", L"شاشة ") + t.substr(std::min(t.size(), t.find_last_not_of(L"0123456789") + 1)); }
        DEVMODEW dm{};
        dm.dmSize = sizeof dm;
        if (known && EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && (dm.dmDisplayOrientation == DMDO_90 || dm.dmDisplayOrientation == DMDO_270)) std::swap(s.w, s.h);
        if (!known) { double k = 25.4 / (96 * dpi_of(m)); s.w = (s.r.right - s.r.left) * k, s.h = (s.r.bottom - s.r.top) * k, s.guess = true; }
        d.push_back(s);
    }
    return d;
}
static string desk_key(const Desk& d) { // these screens together; at another desk there are others
    vector<string> v;
    for (auto& s : d) v.push_back(s.id);
    std::sort(v.begin(), v.end());
    string all;
    for (auto& s : v) all += s;
    return utf8(fmt(L"mouse.desk.%08x", (unsigned)id(all.c_str())));
}
static wstring desk_text(const Desk& d) {
    wstring o;
    for (auto& s : d) o += (o.empty() ? L"" : L";") + wide(s.id) + fmt(L":%.9f,%.9f,%.6f,%.6f", s.x, s.y, s.w, s.h);
    return o;
}
static bool desk_read(const wstring& t, Desk& d) { // all of them, or nothing
    Desk o = d;
    size_t n = 0;
    for (auto& e : split(t, L';')) {
        auto a = split(e, L':');
        auto f = a.size() == 2 ? split(a[1], L',') : vector<wstring>{};
        if (f.size() != 4) continue;
        double v[4];
        for (int i = 0; i < 4; ++i) v[i] = _wtof(f[i].c_str());
        for (auto& s : o) if (wide(s.id) == a[0] && v[2] >= 20 && v[3] >= 20 && v[2] < 20000 && v[3] < 20000 && std::abs(v[0]) < 1e5 && std::abs(v[1]) < 1e5) {
            bool up = (s.r.bottom - s.r.top > s.r.right - s.r.left) != (v[3] > v[2]) && std::abs(v[2] - v[3]) > 1; // turned since then
            if (up) return false;
            s.x = v[0], s.y = v[1], s.w = v[2], s.h = v[3], s.guess = false, ++n;
            break;
        }
    }
    return n == o.size() && n && (d = o, true);
}
static Desk desk_now() {
    Desk d = screens_now();
    if (!desk_read(cfg.s(desk_key(d).c_str()), d)) lay_out(d);
    return d;
}

// ---------------------------------------------------------------- the hook
static std::atomic<bool> resting{false}, sliding{false};
static DWORD hook_thread = 0;
static HANDLE hook_ended = nullptr;
static thread_local Desk* desk = nullptr;
static thread_local RECT here{};           // the screen it was on: a move inside of it costs one comparison
static bool hands_off() {                  // somebody else holds or leads the pointer
    for (int k : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) if (GetAsyncKeyState(k) < 0) return true; // a window or a file is being dragged
    RECT c;
    if (!GetClipCursor(&c) || c.right - c.left < GetSystemMetrics(SM_CXVIRTUALSCREEN) || c.bottom - c.top < GetSystemMetrics(SM_CYVIRTUALSCREEN)) return true;
    CURSORINFO i{sizeof i};
    return !GetCursorInfo(&i) || i.flags != CURSOR_SHOWING;
}
static bool wants(const Desk& d, POINT was, POINT to, bool slide, bool (*busy)(), POINT& out) { // the whole decision
    int a = screen_at(d, was);
    if (a < 0) return false;
    here = d[a].r;
    return !inside(here, to) && !busy() && step(d, a, was, to, slide, out);
}
static LRESULT CALLBACK on_mouse(int code, WPARAM w, LPARAM l) {
    auto* m = (MSLLHOOKSTRUCT*)l;
    // moves made by programs, by touch and by a pen know where they want to go
    if (code == HC_ACTION && w == WM_MOUSEMOVE && !inside(here, m->pt) && !resting && desk && !(m->flags & LLMHF_INJECTED) && (m->dwExtraInfo & 0xFFFFFF00) != 0xFF515700) {
        POINT was, out;
        if (GetCursorPos(&was) && wants(*desk, was, m->pt, sliding, hands_off, out)) {
            for (int i = 0; i < 2; ++i) { // between screens with different scaling Windows misses the place the first time
                POINT q;
                if (!SetCursorPos(out.x, out.y) || (GetCursorPos(&q) && q.x == out.x && q.y == out.y)) break;
            }
            if (int b = screen_at(*desk, out); b >= 0) here = (*desk)[b].r;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
static void hook_stop() {
    if (hook_thread) PostThreadMessageW(hook_thread, WM_QUIT, 0, 0);
    if (hook_ended) WaitForSingleObject(hook_ended, 500), CloseHandle(hook_ended);
    hook_thread = 0, hook_ended = nullptr;
}
static bool hook_start(Desk d) {
    auto* first = new Desk(std::move(d));
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    hook_ended = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE end = nullptr;
    DuplicateHandle(GetCurrentProcess(), hook_ended, GetCurrentProcess(), &end, 0, FALSE, DUPLICATE_SAME_ACCESS);
    static std::atomic<bool> there;
    there = false;
    std::thread([first, ready, end] { // the mouse never waits for our painting
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        MSG m;
        PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
        desk = first, hook_thread = GetCurrentThreadId();
        HHOOK k = SetWindowsHookExW(WH_MOUSE_LL, on_mouse, GetModuleHandleW(nullptr), 0);
        there = k != nullptr, SetEvent(ready);
        while (k && GetMessageW(&m, nullptr, 0, 0) > 0)
            if (m.message == WM_APP + 1) delete desk, desk = (Desk*)m.lParam, here = {};
        if (k) UnhookWindowsHookEx(k);
        delete desk, desk = nullptr;
        SetEvent(end), CloseHandle(end);
    }).detach();
    WaitForSingleObject(ready, 1000), CloseHandle(ready);
    if (!there) hook_stop();
    return there;
}
static void look_around() { // a game or a film in front: Windows alone leads the mouse
    resting = play.on || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY));
}
void across_sync(bool again) {
    if (demo) return;
    bool on = cfg.b("mouse.on", false) && !try_mode; // a second Barq beside the first one leaves the real mouse alone
    sliding = cfg.b("mouse.slide", false);
    Desk d;
    if (on) d = desk_now();
    if (d.size() < 2) return hook_stop();
    if (again) hook_stop(); // Windows drops a hook without a word when it once had to wait for it
    look_around();
    if (!hook_thread) hook_start(d);
    else if (auto* p = new Desk(d); !PostThreadMessageW(hook_thread, WM_APP + 1, 0, (LPARAM)p)) delete p;
}
void across_tick(bool locked) {
    static bool was = false;
    if (was && !locked) across_sync(true);
    was = locked;
    if (hook_thread) look_around();
}
void across_end() { hook_stop(); }

// ---------------------------------------------------------------- the page with the screens
namespace {
struct Ruler : Surface { // a line across a screen, to look along from one screen to the next
    bool flat = true;
    void paint() override {
        Rc r{0, 0, W(), H()};
        fill(r, 0, rgb(0x101014, .85f));
        fill(flat ? Rc{0, H() / 3, W(), H() / 3} : Rc{W() / 3, 0, W() / 3, H()}, 0, rgb(0xffd23d));
    }
};
struct Aim : Surface { // a line on a screen at the side, to be dragged until it goes on from the one in the middle
    RECT in{};
    int row = 0, off = 0;     // where the line is; how far from it the mouse took it
    bool grip_right = false;
    std::function<void()> moved, let_go;
    void put(int r) { row = std::clamp(r, (int)in.top + 2, (int)in.bottom - 3), place(in.left, row - 24, in.right - in.left, 49); }
    void paint() override {
        Rc r{0, 0, W(), H()};
        uint64_t k = id("aim");
        fill(r, 0, rgb(0, .01f)); // so that it can be taken anywhere
        float y = 24 / s, w = 118;
        fill({0, y - 1 / s, W(), 3 / s}, 0, held == k ? rgb(0xffffff) : rgb(0x3ddc84));
        Rc g{grip_right ? W() - w - 40 : 40, y - 15, w, 30};
        fill(g, 15, rgb(0x101014, .92f)), stroke(g, 15, rgb(0x3ddc84), 1.5f), text(T(L"↕  Drag me", L"↕  اسحبني"), g, 13, rgb(0xffffff), CENTER, 650);
        hit(k, r, [this](const Ev& e) {
            POINT p;
            GetCursorPos(&p);
            if (e.kind == DOWN) { off = p.y - row; return; }
            if (e.kind == WHEEL) put(row - e.wheel);
            else if (e.kind == DRAG) put(p.y - off);
            touch(), e.kind == DRAG ? moved() : let_go();
        }, DOWN | DRAG | UP | WHEEL);
    }
};
struct ScreensWin : WinFrame {
    vector<Aim*> aims;
    double t1 = 0, t2 = 0;    // the two heights
    bool aiming = false;
    int base = -1;
    bool aim_at(size_t i) const { return base >= 0 && (int)i != base && (touches(d[base].r, d[i].r, LEFT_) || touches(d[base].r, d[i].r, RIGHT_)); }
    void find_base() { base = -1; for (size_t i = 0; i < d.size(); ++i) if (!d[i].r.left && !d[i].r.top) base = (int)i; }
    bool can_aim() { find_base(); for (size_t i = 0; i < d.size(); ++i) if (aim_at(i)) return true; return false; }
    void aim(bool on) {
        for (auto* a : aims) a->hide(), a->dead = true;
        aims.clear(), aiming = on && can_aim();
        if (on) lines = false;
        rulers();
        if (!aiming) return;
        double lo = d[base].y, hi = lo + d[base].h;
        for (size_t i = 0; i < d.size(); ++i) if (aim_at(i)) lo = std::max(lo, d[i].y), hi = std::min(hi, d[i].y + d[i].h);
        if (hi - lo < 60) lo = d[base].y + d[base].h * .25, hi = d[base].y + d[base].h * .75;
        t1 = lo + (hi - lo) * .2, t2 = lo + (hi - lo) * .8;
        auto& m = d[base];
        auto row = [](const Scr& s_, double t) { return s_.r.top + cell(t, s_.y, s_.py(), s_.r.bottom - s_.r.top); };
        for (double* t : {&t1, &t2}) {
            int y = row(m, *t);
            *t = m.y + (y + .5 - m.r.top) * m.py(); // the middle of that very line
            auto* r = new Ruler;
            r->through = true, r->create(true, L"Barq ruler"), r->place(m.r.left, y - 1, m.r.right - m.r.left, 3), r->show(), rul.push_back(r);
        }
        for (size_t i = 0; i < d.size(); ++i) if (aim_at(i)) {
            Aim* two[2];
            for (int n : {0, 1}) {
                auto* a = two[n] = new Aim;
                a->in = d[i].r, a->grip_right = d[i].r.right == m.r.left;
                a->create(true, L"Barq line"), a->put(row(d[i], n ? t2 : t1)), a->show(), aims.push_back(a);
            }
            auto set = [this, i, a = two[0], b = two[1]](bool done) {
                if (i >= d.size() || !match(d[i], t1, t2, a->row, b->row)) return;
                beside(), choose(sel);
                if (done) cfg.set(desk_key(d).c_str(), desk_text(d));
                touch();
            };
            for (auto* a : two) a->moved = [set] { set(false); }, a->let_go = [set] { set(true); };
        }
    }
    Desk d;
    int sel = -1, held_ = -1;
    float gx = 0, gy = 0, k = 1, ox = 0, oy = 0; // where it was taken; how large and where it is drawn
    double bx = 0, by = 0;
    Edit inch;
    bool lines = false;
    vector<Ruler*> rul;
    ScreensWin() : WinFrame(0xE7F4, T(L"Mouse between screens", L"الماوس بين الشاشات")) {
        read();
        for (size_t i = 0; i < d.size() && sel < 0; ++i) if (d[i].r.left || d[i].r.top) sel = (int)i;
        if (sel < 0 && !d.empty()) sel = 0;
        choose(sel);
        inch.enter = [this] {
            double v = _wtof(trim(inch.t).c_str());
            if (sel >= 0 && v >= 3 && v <= 200) resize(sel, v);
            choose(sel), focus = nullptr;
        };
    }
    void read() { if (aiming) aim(false); d = desk_now(); if (sel >= (int)d.size()) sel = (int)d.size() - 1; }
    void choose(int i) { sel = i; if (i >= 0) inch.put(fmt(L"%.1f", std::hypot(d[i].w, d[i].h) / 25.4)); }
    void resize(int i, double in) { // square pixels; its middle stays where it is
        auto& s = d[i];
        double pw_ = s.r.right - s.r.left, ph_ = s.r.bottom - s.r.top, m = in * 25.4 / std::hypot(pw_, ph_), cx = s.x + s.w / 2, cy = s.y + s.h / 2;
        s.w = pw_ * m, s.h = ph_ * m, s.x = cx - s.w / 2, s.y = cy - s.h / 2;
        beside(), keep();
    }
    void beside() { // the other direction follows from the arrangement of Windows
        Desk o = d;
        lay_out(o);
        for (size_t i = 0; i < d.size(); ++i) { if (!along(i, true)) d[i].y = o[i].y; if (!along(i, false)) d[i].x = o[i].x; }
    }
    void keep() { if (aiming) aim(false); cfg.set(desk_key(d).c_str(), desk_text(d)), rulers(); }
    bool along(size_t i, bool up) const { // it has a neighbour at the side, so its height matters; or above or below, so its place sideways does
        for (size_t j = 0; j < d.size(); ++j) if (j != i && (up ? touches(d[i].r, d[j].r, LEFT_) || touches(d[i].r, d[j].r, RIGHT_) : touches(d[i].r, d[j].r, UP_) || touches(d[i].r, d[j].r, DOWN_))) return true;
        return false;
    }
    void nudge(int i, int nx, int ny) { // by whole pixels of this screen
        if (i < 0) return;
        if (nx && along(i, false)) d[i].x += nx * d[i].px();
        if (ny && along(i, true)) d[i].y += ny * d[i].py();
        keep();
    }
    bool key(WPARAM w) override {
        if (!focus && w >= VK_LEFT && w <= VK_DOWN) {
            int n = GetKeyState(VK_SHIFT) < 0 ? 10 : 1;
            return nudge(sel, w == VK_LEFT ? -n : w == VK_RIGHT ? n : 0, w == VK_UP ? -n : w == VK_DOWN ? n : 0), true;
        }
        if (w == VK_ESCAPE && focus) return focus = nullptr, choose(sel), true;
        return WinFrame::key(w);
    }
    void rulers() {
        for (auto* r : rul) r->hide(), r->dead = true;
        rul.clear();
        if (aiming || !lines || d.size() < 2) return;
        bool flat = false;
        for (size_t i = 0; i < d.size(); ++i) flat |= along(i, true);
        double lo = -1e9, hi = 1e9;
        for (size_t i = 0; i < d.size(); ++i) if (along(i, flat)) lo = std::max(lo, flat ? d[i].y : d[i].x), hi = std::min(hi, flat ? d[i].y + d[i].h : d[i].x + d[i].w);
        if (hi - lo < 10) return;
        for (size_t i = 0; i < d.size(); ++i) if (along(i, flat)) for (double t : {.15, .5, .85}) {
            auto& s_ = d[i];
            double at = lo + (hi - lo) * t;
            auto* r = new Ruler;
            r->flat = flat, r->through = true, r->create(true, L"Barq ruler");
            if (flat) r->place(s_.r.left, s_.r.top + cell(at, s_.y, s_.py(), s_.r.bottom - s_.r.top) - 1, s_.r.right - s_.r.left, 3);
            else r->place(s_.r.left + cell(at, s_.x, s_.px(), s_.r.right - s_.r.left) - 1, s_.r.top, 3, s_.r.bottom - s_.r.top);
            r->show(), rul.push_back(r);
        }
    }
    void closed() override;
    wstring words(int i) { // where its edge meets the neighbour, to the pixel
        auto& s_ = d[i];
        bool up = along(i, true);
        for (int side : {0, 1, 2, 3}) for (size_t j = 0; j < d.size(); ++j) {
            if ((int)j == i || (side < UP_) != up || !touches(s_.r, d[j].r, side)) continue;
            auto& o = d[j];
            double at = up ? (s_.y - o.y) / o.py() : (s_.x - o.x) / o.px();
            int n = (int)std::lround(at);
            const wchar_t* f = up ? n >= 0 ? T(L"Its upper edge is %d pixels below the upper edge of %s", L"حافته اللي فوق أوطى بـ %d بكسل من حافة %s") : T(L"Its upper edge is %d pixels above the upper edge of %s", L"حافته اللي فوق أعلى بـ %d بكسل من حافة %s")
                                  : n >= 0 ? T(L"Its left edge is %d pixels right of the left edge of %s", L"حافته الشمال أيمن بـ %d بكسل من حافة %s") : T(L"Its left edge is %d pixels left of the left edge of %s", L"حافته الشمال أيسر بـ %d بكسل من حافة %s");
            return fmt(f, std::abs(n), title(o).c_str());
        }
        return L"";
    }
    static wstring title(const Scr& s) { return L"\u200E" + s.name + L"\u200E"; }
    void canvas(Rc c) {
        fill(c, 16 * th.radius, th.fill);
        bool was = rtl; // it shows the desk as it is, also in Arabic
        if (rtl) c.x = W() - c.r();
        rtl = false;
        if (held_ < 0) {
            double l = 1e9, t = 1e9, r = -1e9, b = -1e9;
            for (auto& s_ : d) l = std::min(l, s_.x), t = std::min(t, s_.y), r = std::max(r, s_.x + s_.w), b = std::max(b, s_.y + s_.h);
            k = (float)std::min((c.w - 48) / (r - l), (c.h - 56) / (b - t)), ox = c.cx() - (float)((l + r) / 2 * k), oy = c.cy() - (float)((t + b) / 2 * k);
        }
        size_t from = hits.size();
        clip(c);
        for (size_t n = 0; n <= d.size(); ++n) { // the chosen one last, on top
            int i = n < d.size() ? (int)n : sel;
            if (i < 0 || (n < d.size() && i == sel)) continue;
            auto& s_ = d[i];
            Rc q{ox + (float)s_.x * k, oy + (float)s_.y * k, (float)s_.w * k, (float)s_.h * k};
            q = q.in(1);
            uint64_t h_ = id("scr", i);
            bool on = i == sel;
            fill(q, 8, th.tint), fill(q, 8, on ? fade(th.accent, .35f) : mix(th.fill2, fade(th.accent, .3f), hov(h_))), stroke(q, 8, on ? th.accent : th.line, on ? 2.f : 1.f);
            float s1 = std::min(15.f, q.w / 9);
            text(s_.name, {q.x + 6, q.cy() - 26, q.w - 12, 20}, s1, th.text, CENTER, 650);
            text(fmt(L"%d × %d", s_.r.right - s_.r.left, s_.r.bottom - s_.r.top), {q.x + 4, q.cy() - 5, q.w - 8, 18}, std::min(12.5f, q.w / 9), th.dim, CENTER);
            text(fmt(L"%.0f × %.0f mm", s_.w, s_.h), {q.x + 4, q.cy() + 13, q.w - 8, 18}, std::min(12.f, q.w / 9), s_.guess ? rgb(0xf5a524) : th.dim, CENTER);
            hit(h_, q, [this, i](const Ev& e) {
                if (e.kind == DOWN) { focus = nullptr, choose(i), held_ = i, gx = mx, gy = my, bx = d[i].x, by = d[i].y; return; }
                if (held_ != i) return;
                if (along(i, false)) d[i].x = bx + std::round((mx - gx) / k / d[i].px()) * d[i].px();
                if (along(i, true)) d[i].y = by + std::round((my - gy) / k / d[i].py()) * d[i].py();
                if (e.kind == UP) { held_ = -1; if (d[i].x != bx || d[i].y != by) keep(); }
                else if (lines) rulers();
            }, DOWN | DRAG | UP);
        }
        unclip(), trim_hits(from, c);
        rtl = was;
    }
    void paint() override {
        Rc r = frame_();
        if (d.size() < 2) return text(T(L"There is only one screen now. With a second one you can set it up here.", L"في شاشة وحدة هسا. لما توصل ثانية بتقدر تضبطها من هون."), {r.x, r.y + 120, r.w, 40}, 15, th.dim, CENTER);
        text(T(L"The screens as they stand on your desk, drawn to scale. Drag one up or down until it fits, or use the arrow keys: one press is one pixel, with Shift ten.",
               L"الشاشات زي ما هي على مكتبك، بحجمها الحقيقي. اسحب الشاشة لفوق أو لتحت لتزبط، أو بالأسهم: كل كبسة بكسل واحد، ومع Shift عشرة."), {r.x, r.y - 6, r.w, 38}, 13, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
        canvas({r.x, r.y + 38, r.w, r.h - 38 - 196 - 60});
        if (can_aim()) {
            Rc b{r.x, r.b() - 196 - 52, r.w, 46};
            fill(b, 14 * th.radius, th.fill);
            text(aiming ? T(L"Drag the green lines on the screens at the side until they go on straight from the yellow ones. The wheel moves one pixel.",
                            L"اسحب الخطوط الخضرا على الشاشات الجانبية لحد ما تكمّل دغري مع الصفرا. وعجلة الماوس بتحرّك بكسل واحد.")
                        : T(L"The surest way: fit them by eye, with two lines on each screen.", L"أضمن طريقة: زبّطها بعينك، بخطين على كل شاشة."), {b.x + 16, b.y, b.w - 226, b.h - 1}, 12.5f, th.text, LEFT, 500, TF_WRAP);
            button(id("aim"), {b.r() - 196, b.y + 5, 190, 36}, aiming ? 0xE73E : 0xECC8, aiming ? T(L"It fits", L"زبطت") : T(L"Fit by eye", L"زبّطها بالنظر"), [this] { aim(!aiming); }, true);
        }
        float y = r.b() - 184;
        auto& s_ = d[sel];
        text(title(s_), {r.x + 4, y, 300, 26}, 17, th.text, LEFT, 700), text(words(sel), {r.x + 4, y + 26, r.w - 260, 20}, 12.5f, th.dim);
        if (s_.guess) text(T(L"This screen does not say how large it is. Type its size.", L"هالشاشة ما بتحكي قديش حجمها. اكتبه إنت."), {r.x + 4, y + 46, r.w - 260, 20}, 12.5f, rgb(0xf5a524), LEFT, 600);
        text(T(L"Size, corner to corner", L"الحجم من زاوية لزاوية"), {r.r() - 250, y - 2, 250, 20}, 12.5f, th.dim);
        field(id("inch"), {r.r() - 250, y + 20, 116, 38}, inch, L"24", 0), text(T(L"inches", L"إنش"), {r.r() - 126, y + 20, 48, 38}, 13, th.text);
        button(id("ok"), {r.r() - 78, y + 20, 78, 38}, 0, T(L"Set", L"اعتمد"), [this] { inch.enter(); }, true);
        y += 74;
        Rc a{r.x, y, r.w, 50};
        fill(a, 14 * th.radius, th.fill);
        text(T(L"The mouse crosses at the same real height", L"الماوس بيقطع على نفس الارتفاع الحقيقي"), {a.x + 16, a.y, a.w - 100, a.h - 1}, 14, th.text, LEFT, 600);
        toggle(id("on"), {a.r() - 62, a.cy() - 12, 44, 24}, cfg.b("mouse.on", false), [](bool v) { cfg.set("mouse.on", v); });
        y += 60;
        button(id("lines"), {r.x, y, 250, 38}, 0xED5E, lines ? T(L"Take the lines away", L"شيل الخطوط") : T(L"Lines across the screens", L"خطوط على الشاشات"), [this] { if (aiming) aim(false); lines = !lines, rulers(); }, lines);
        button(id("again"), {r.r() - 200, y, 200, 38}, 0xE7A7, T(L"Start again", L"من الأول"), [this] { if (aiming) aim(false); cfg.set(desk_key(d).c_str(), wstring()), read(), choose(sel), rulers(); });
        text(T(L"If they go straight on from screen to screen, it fits.", L"إذا بيكمّلوا دغري من شاشة لشاشة، فهي مزبوطة."), {r.x + 264, y, r.w - 264 - 212, 38}, 12, th.dim, LEFT, 400, TF_WRAP);
    }
};
}
static ScreensWin* win = nullptr;
void ScreensWin::closed() { dead = true, lines = false, aim(false); if (win == this) win = nullptr; }
void across_open() {
    if (!win) win = new ScreensWin, win->start(880, 720, T(L"Mouse between screens", L"الماوس بين الشاشات"));
    win->show(true), activate(win->h);
}
void across_screens() { // screens came, went, or were turned
    across_sync(false);
    if (win) win->read(), win->choose(win->sel), win->rulers(), win->touch();
}
void across_changed() { across_sync(false); if (win) win->touch(); }
void across_rows(Surface& u, Rows& s) {
    s.head(T(L"Mouse between screens", L"الماوس بين الشاشات"));
    s.sw(T(L"Cross at the same real height", L"يقطع على نفس الارتفاع الحقيقي"), T(L"Between screens of different size it no longer jumps up or down. Rests during games and films.", L"بين شاشات أحجامها مختلفة ما بيعود ينط لفوق أو لتحت. وبيرتاح وقت اللعب والأفلام."), "mouse.on", false);
    if (cfg.b("mouse.on", false)) s.sw(T(L"Also where no screen is beside it", L"وكمان وين ما في شاشة جنبه"), T(L"It goes to the nearest end instead of stopping at the edge", L"بيروح لأقرب طرف بدل ما يوقف عند الحافة"), "mouse.slide", false);
    u.button(id("acrossopen"), {s.x, s.y, 250, 38}, 0xE7F4, T(L"Set up the screens", L"اضبط الشاشات"), across_open), s.y += 50;
}

// ---------------------------------------------------------------- checks: only sums, the real mouse is never moved
static Desk desk_of(std::initializer_list<Scr> v) { Desk d(v); for (size_t i = 0; i < d.size(); ++i) d[i].id = "s" + std::to_string(i); lay_out(d); return d; }
static double mm_y(const Scr& s, int y) { return s.y + (y + .5 - s.r.top) * s.py(); }
static double mm_x(const Scr& s, int x) { return s.x + (x + .5 - s.r.left) * s.px(); }
static bool idle() { return false; }
static bool busy_() { return true; }
static bool crossings(const Desk& d) { // every pixel of every edge: arrives where it is seen, and comes back
    for (int a = 0; a < (int)d.size(); ++a) for (int side = 0; side < 4; ++side) {
        const Scr& A = d[a];
        bool flat = side < UP_;
        for (int i = flat ? A.r.top : A.r.left; i < (flat ? A.r.bottom : A.r.right); ++i) {
            POINT was = flat ? POINT{side == LEFT_ ? A.r.left : A.r.right - 1, i} : POINT{i, side == UP_ ? A.r.top : A.r.bottom - 1}, to = was, out{-9999, -9999};
            (flat ? to.x : to.y) += side == LEFT_ || side == UP_ ? -1 : 1;
            bool moved = step(d, a, was, to, false, out);
            double mm = flat ? mm_y(A, i) : mm_x(A, i);
            int b = neighbour(d, a, side, mm, false);
            if (!moved) { // Windows does it alone: straight across, or the outer edge
                if (int q = screen_at(d, to); q >= 0) { if (b < 0) return false; out = to; }
                else if (b < 0) continue;
                else return false;
            }
            int c = screen_at(d, out);
            if (b < 0) { if (moved && (out.x != was.x || out.y != was.y)) return false; continue; } // stays
            if (c != b) return false;
            const Scr& B = d[b];
            double size = flat ? B.py() : B.px(), there = flat ? mm_y(B, out.y) : mm_x(B, out.x), lo = flat ? B.y : B.x, hi = lo + (flat ? B.h : B.w);
            if (mm >= lo && mm < hi && std::abs(there - mm) > size / 2 + 1e-6) return false; // not more than half a pixel off
            int deep = side == LEFT_ ? B.r.right - 1 - out.x : side == RIGHT_ ? out.x - B.r.left : side == UP_ ? B.r.bottom - 1 - out.y : out.y - B.r.top;
            if (deep < 0 || deep > (flat ? A.px() / B.px() : A.py() / B.py())) return false; // one pixel over there may be several here
            // and back again: on a screen with finer pixels to the very same line
            if (mm < lo || mm >= hi || size > (flat ? A.py() : A.px()) || neighbour(d, b, side ^ 1, there, false) != a) continue;
            POINT on = out, home{-9999, -9999};
            (flat ? on.x : on.y) += side == LEFT_ || side == UP_ ? deep + 1 : -deep - 1;
            if (!step(d, b, out, on, false, home)) home = on;
            if (flat ? home.y != was.y : home.x != was.x) return false;
        }
    }
    return true;
}
bool selftest_across() {
    // a full HD screen of 27 inches in the middle, two of 19 inches with 1440x900 beside it, a little lower
    Desk d = desk_of({{{0, 0, 1920, 1080}, 0, 0, 597, 336}, {{1920, 124, 3360, 1024}, 0, 0, 408, 255}, {{-1440, 119, 0, 1019}, 0, 0, 410, 256}});
    bool ok = crossings(d) && std::abs(d[1].y - 51.0778) < .001 && d[1].x == 597 && d[2].x == -410;
    POINT o{};
    ok &= !step(d, 0, {1919, 574}, {1920, 574}, false, o); // in the middle both agree, nothing is touched
    ok &= step(d, 0, {1919, 200}, {1925, 200}, false, o) && o.x == 1926 && o.y == 124 + (int)((200.5 * 336 / 1080 - d[1].y) / (255. / 900)); // finer pixels: one more to the side as well
    ok &= step(d, 0, {1919, 100}, {1930, 100}, false, o) && o.x == 1919 && o.y == 100;       // nobody is beside it up there
    ok &= step(d, 0, {1919, 150}, {1930, 150}, false, o) && o.x == 1919 && o.y == 150;       // Windows would let it through here, on the desk there is nothing
    ok &= step(d, 0, {1919, 100}, {1930, 100}, true, o) && o.x > 1920 && o.y == 124 && step(d, 0, {1919, 1079}, {1930, 1079}, true, o) && o.y == 1023;
    ok &= !step(d, 0, {900, 0}, {900, -40}, false, o) && !step(d, 0, {900, 1079}, {905, 1100}, false, o) && !step(d, 1, {3359, 300}, {3400, 300}, false, o); // the outer edges belong to Windows
    ok &= step(d, 0, {1910, 1075}, {1930, 1090}, false, o) && o.x == 1919 && o.y == 1079;    // into the corner
    ok &= step(d, 1, {1920, 130}, {1880, 110}, false, o) && o.x < 1920 && o.x > 1880 && o.y < 200 && screen_at(d, o) == 0; // over the corner, to the side first
    ok &= step(d, 1, {1925, 600}, {-3000, 600}, false, o) && o.x == 0;                       // thrown: never past the next screen
    // one press of an arrow key is one pixel, for every row
    for (int n : {1, -1, 7, -23}) {
        Desk e = d;
        e[1].y += n * e[1].py();
        for (int y = 300; y < 800; ++y) {
            POINT p{1920, y}, q{1920, y};
            step(d, 0, {1919, y}, {1920, y}, false, p), step(e, 0, {1919, y}, {1920, y}, false, q);
            ok &= q.y == p.y - n;
        }
        // written down and read again it is still the same pixel
        Desk f = e;
        for (auto& s : f) s.x = s.y = 0;
        ok &= desk_read(desk_text(e), f);
        for (int y = 200; y < 900; ++y) { POINT p{1920, y}, q = p; step(e, 0, {1919, y}, {1920, y}, false, p), step(f, 0, {1919, y}, {1920, y}, false, q); ok &= p.y == q.y; }
    }
    // an upright one, one with 4K and 150 %, two above each other at one edge, one below, and sizes that do not fit at all
    ok &= crossings(desk_of({{{0, 0, 3840, 2160}, 0, 0, 597, 336}, {{3840, -300, 4920, 1620}, 0, 0, 299, 531}}));
    Desk two = desk_of({{{0, 0, 2560, 2880}, 0, 0, 465, 523}, {{2560, 0, 4480, 1080}, 0, 0, 531, 299}, {{2560, 1080, 4480, 2160}, 0, 0, 597, 336}, {{0, 2880, 1920, 4080}, 0, 0, 301, 188}});
    ok &= crossings(two) && two[1].y + two[1].h <= two[2].y + 1e-3;
    two[1].y -= 40, two[2].y += 40; // thick frames between the two: one goes to the nearer
    double gap = (two[1].y + two[1].h + two[2].y) / 2;
    ok &= crossings(two) && neighbour(two, 0, RIGHT_, gap - 5, false) == 1 && neighbour(two, 0, RIGHT_, gap + 5, false) == 2 && neighbour(two, 0, RIGHT_, two[1].y - 1, false) == -1;
    ok &= crossings(desk_of({{{0, 0, 1366, 768}, 0, 0, 309, 174}, {{-500, -2160, 3340, 0}, 0, 0, 1210, 680}, {{1366, 700, 2390, 1468}, 0, 0, 304, 228}}));
    ok &= crossings(desk_of({{{0, 0, 800, 600}, 0, 0, 100, 75}, {{800, 599, 2720, 1679}, 0, 0, 1600, 900}})); // one single row in common
    // many made up ones, always the same
    unsigned seed = 7;
    auto rnd = [&](int a, int b) { seed = seed * 1103515245 + 12345; return a + (int)((seed >> 16) % (unsigned)(b - a + 1)); };
    for (int n = 0; n < 60 && ok; ++n) {
        int w = rnd(640, 1600), h = rnd(480, 1200), w2 = rnd(640, 1600), h2 = rnd(480, 1200), at = rnd(-h2 + 1, h - 1), w3 = rnd(640, 1600), h3 = rnd(480, 1200), up = rnd(-w3 + 1, w - 1);
        if (at < 0) up = std::min(up, w - w3); // they must not overlap in Windows either; now they stand side by side
        ok &= crossings(desk_of({{{0, 0, w, h}, 0, 0, (double)rnd(200, 900), (double)rnd(150, 600)}, {{w, at, w + w2, at + h2}, 0, 0, (double)rnd(200, 900), (double)rnd(150, 600)}, {{up, -h3, up + w3, 0}, 0, 0, (double)rnd(200, 900), (double)rnd(150, 600)}}));
    }
    // by eye: whatever a screen says about itself, two lines are enough
    for (double real : {.21, .2833, .35}) {
        Desk e = d, f = d;
        e[1].y = 31, e[1].w = 1440 * real, e[1].h = 900 * real; // how it truly stands
        auto row = [&](double t) { return 124 + (int)std::floor((t - 31) / real); };
        double a = 31 + (row(90) - 124 + .5) * real, b = 31 + (row(200) - 124 + .5) * real;
        ok &= match(f[1], a, b, row(90), row(200)) && std::abs(f[1].y - 31) < .01 && std::abs(f[1].h - e[1].h) < .01 && std::abs(f[1].w - e[1].w) < .01;
        for (int y = 200; y < 600; ++y) { POINT p{1920, y}, q = p; step(e, 0, {1919, y}, {1920, y}, false, p), step(f, 0, {1919, y}, {1920, y}, false, q); ok &= std::abs(p.y - q.y) <= 1; }
        ok &= !match(f[1], a, b, 300, 310) && !match(f[1], a, b, 500, 200);
    }
    // while a window is dragged, or a program holds the pointer, nothing happens; neither does anything in the middle of a screen
    ok &= wants(d, {1919, 200}, {1925, 200}, false, idle, o) && !wants(d, {1919, 200}, {1925, 200}, false, busy_, o) && !wants(d, {5, 5}, {800, 600}, false, idle, o) && !wants(d, {9999, 9999}, {1, 1}, false, idle, o);
    ok &= inside(here, {5, 5}) && screen_at(d, {1920, 50}) == -1;
    here = {};
    // what a screen says about itself
    BYTE e[128] = {0, 255, 255, 255, 255, 255, 255, 0};
    double w = 0, h = 0;
    wstring name;
    e[21] = 60, e[22] = 34, e[54] = 2, e[66] = 0x55, e[67] = 0x50, e[68] = 0x21, e[75] = 0xFC, memcpy(e + 77, "Test 27\n   ", 11);
    ok &= edid_size(e, 128, w, h, name) && w == 597 && h == 336 && name == L"Test 27";
    e[66] = 160, e[67] = 90, e[68] = 0; // "16 by 9" where millimetres belong
    ok &= edid_size(e, 128, w, h, name = L"") && w == 600 && h == 340;
    e[21] = 0;
    ok &= !edid_size(e, 128, w, h, name) && !edid_size(e, 100, w, h, name);
    Desk g = d;
    g[1].r = {1920, 0, 2820, 1440}; // turned since it was written down
    ok &= !desk_read(desk_text(d), g) && !desk_read(L"s0:0,0,597,336", g = d) && !desk_read(L"", g) && !desk_read(L"s0:0,0,1,1;s1:1,1,1,1;s2:1,1,1,1", g);
    return ok;
}
#ifdef BARQ_PROF
void test_across(int n) { // 0: what one move costs, 1: a hook on this desktop, which nobody sees, for a moment; the pointer is never set
    LARGE_INTEGER a, b, f;
    QueryPerformanceFrequency(&f);
    wstring o;
    Desk d = desk_of({{{0, 0, 1920, 1080}, 0, 0, 597, 336}, {{1920, 124, 3360, 1024}, 0, 0, 408, 255}, {{-1440, 119, 0, 1019}, 0, 0, 410, 256}});
    if (n == 0) {
        const int N = 1000000;
        auto ns = [&] { return (b.QuadPart - a.QuadPart) * 1e9 / f.QuadPart; };
        here = d[0].r;
        MSLLHOOKSTRUCT m{};
        QueryPerformanceCounter(&a);
        for (int i = 0; i < N; ++i) m.pt = {i % 1900, i % 1000}, on_mouse(HC_ACTION, WM_MOUSEMOVE, (LPARAM)&m);
        QueryPerformanceCounter(&b), o += fmt(L"inside a screen %.0f ns\n", ns() / N);
        POINT p;
        int k = 0;
        QueryPerformanceCounter(&a);
        for (int i = 0; i < N; ++i) k += wants(d, {1919, i % 1000}, {1924, i % 1000}, false, idle, p);
        QueryPerformanceCounter(&b), o += fmt(L"the decision at an edge %.0f ns (%d)\n", ns() / N, k);
        QueryPerformanceCounter(&a);
        for (int i = 0; i < 1000; ++i) k += hands_off() + GetCursorPos(&p);
        QueryPerformanceCounter(&b), o += fmt(L"looking who holds the pointer %.0f ns\n", ns() / 1000);
    } else {
        bool on = hook_start(d);
        QueryPerformanceCounter(&a);
        auto* q = new Desk(d);
        bool said = PostThreadMessageW(hook_thread, WM_APP + 1, 0, (LPARAM)q);
        hook_stop();
        QueryPerformanceCounter(&b);
        o = fmt(L"hook %d, told %d, ended in %.1f ms\n", on, said, (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart);
    }
    write_file(data_dir() + L"\\across.txt", utf8(o));
}
#endif
