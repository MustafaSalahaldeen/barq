// Strokes with the mouse: the right button is held, the mouse goes up, down, left or right (or round one corner), and
// something happens. An ordinary right click stays what it is: it is handed on as soon as the button is up again.
// Held still for a moment first, the button belongs to the program: files are dragged with it as ever.
#include "core.h"
#include <atomic>
#include <mutex>
#include <thread>

static constexpr ULONG_PTR OURS = 0x42415251;       // our own clicks come through the hook as well
static constexpr UINT_PTR T_FREE = 422;

// ================================================================ what was drawn
namespace {
struct Way { const char* id; const wchar_t *en, *arb, *usual; };
struct Stroke {                             // letters: L R U D, at most two of them
    POINT from{}, last{};
    string way;
    bool lost = false;                      // a third corner: nobody means that
    void start(POINT p) { *this = {}, from = last = p; }
    bool feed(POINT p, int unit) {          // true: another direction was added
        int dx = p.x - last.x, dy = p.y - last.y, ax = std::abs(dx), ay = std::abs(dy);
        char c = ax >= ay ? dx < 0 ? 'L' : 'R' : dy < 0 ? 'U' : 'D';
        bool same = !way.empty() && way.back() == c;
        if (std::max(ax, ay) < (same || way.empty() ? unit : unit * 3 / 2)) return false;
        if (!same && std::max(ax, ay) * 2 < std::min(ax, ay) * 3) { if (std::max(ax, ay) > unit * 3) last = p; return false; } // slanting: neither one
        last = p;
        if (same) return false;
        if (way.size() == 2) lost = true; else way += c;
        return true;
    }
};
}
static const Way ways[] = {
    {"L", L"To the left", L"لليسار", L"barq:wback"}, {"R", L"To the right", L"لليمين", L"barq:wnext"},
    {"U", L"Up", L"لفوق", L"barq:wmax"}, {"D", L"Down", L"لتحت", L"barq:wmin"},
    {"DR", L"Down, then right", L"لتحت وبعدين يمين", L"barq:wclose"}, {"DL", L"Down, then left", L"لتحت وبعدين يسار", L"barq:desktop"},
    {"UR", L"Up, then right", L"لفوق وبعدين يمين", L"barq:wfresh"}, {"UL", L"Up, then left", L"لفوق وبعدين يسار", L""},
};
static App act_of(const string& way) {
    for (auto& w : ways) if (way == w.id) {
        string k = "strokes." + way;
        if (!cfg.v.count(k)) return *w.usual ? App{L"", w.usual, L"", w.usual, L""} : App{};
        auto v = apps_read(cfg.s(k.c_str()));
        return v.empty() ? App{} : v[0];
    }
    return {};
}

// ================================================================ the line on the screen
namespace {
struct Trail : Surface {
    vector<POINT> p;
    string way;
    bool lost = false;
    ~Trail();
    void closed() override { dead = true; }
    static void arrow(Pic& g, const string& w, float x, float y, float k, Col c) { // the way as an arrow, k: how long
        vector<P2> v{{0, 0}};
        for (char d : w) { P2 a = v.back(); v.push_back({a.x + (d == 'R' ? k : d == 'L' ? -k : 0), a.y + (d == 'D' ? k : d == 'U' ? -k : 0)}); }
        float l = 9e9f, r = -9e9f, t = 9e9f, b = -9e9f;
        for (auto& q : v) l = std::min(l, q.x), r = std::max(r, q.x), t = std::min(t, q.y), b = std::max(b, q.y);
        for (auto& q : v) q.x += x - (l + r) / 2, q.y += y - (t + b) / 2;
        g.curve(v, 2.4f, c, false);
        P2 e = v.back(), f = v[v.size() - 2];
        float ux = (e.x - f.x) / k, uy = (e.y - f.y) / k, z = 5;
        g.curve({{e.x - ux * z - uy * z, e.y - uy * z + ux * z}, e, {e.x - ux * z + uy * z, e.y - uy * z - ux * z}}, 2.4f, c, false);
    }
    void lay() { // as large as what is on it, in steps: a window that changes its size with every move would be slow
        LONG l = p[0].x, r = l, t = p[0].y, b = t;
        for (auto& q : p) l = std::min(l, q.x), r = std::max(r, q.x), t = std::min(t, q.y), b = std::max(b, q.y);
        LONG wide_ = (LONG)(170 * s), up = (LONG)(84 * s);
        l = std::min(l - 20, p[0].x - wide_), r = std::max(r + 20, p[0].x + wide_), t = std::min(t - 20, p[0].y - up), b = std::max(b + 20, p[0].y + up);
        auto down = [](LONG v) { return v & ~127L; };
        l = down(l), t = down(t), r = down(r) + 128, b = down(b) + 128;
        if (l != px || t != py || r - l != pw || b - t != ph) place(l, t, r - l, b - t);
    }
    void paint() override {
        const Col c = lost ? th.dim : th.accent;
        if (cfg.b("strokes.line", true) && p.size() > 1) pic({0, 0, W(), H()}, W(), [&](Pic& g) {
            vector<P2> v;
            for (auto& q : p) v.push_back({(q.x - px) / s, (q.y - py) / s});
            g.curve(v, 7, rgb(0, .28f), false), g.curve(v, 4.5f, c, false);
        });
        if (way.empty()) return;
        App a = lost ? App{} : act_of(way);
        wstring t = lost ? T(L"Not this one", L"مش هاي") : a.target.empty() ? T(L"Nothing chosen", L"ما في إشي مختار") : act_name(a);
        float w = std::min(320.f, tw(t, 14, 600) + 66), cx = (p[0].x - px) / s, cy = (p[0].y - py) / s;
        Rc r{cx - w / 2, way[0] == 'U' ? cy + 26 : cy - 66, w, 40}; // where the hand does not go
        shadow(r, 20, 8, .12f), glass(r, 20 * th.radius, .5f);
        pic({r.x + 8, r.y, 40, 40}, 40, [&](Pic& g) { arrow(g, way, 20, 20, way.size() > 1 ? 11.f : 16.f, c); });
        text(t, {r.x + 50, r.y, r.w - 60, r.h - 1}, 14, a.target.empty() ? th.dim : th.text, LEFT, 600);
    }
};
}
static Trail* trail = nullptr;
Trail::~Trail() { if (trail == this) trail = nullptr; }
static HWND target = nullptr;               // the window under the stroke
static void drawn(const vector<POINT>& p, const string& way, bool lost) {
    if (!cfg.b("strokes.show", true) || p.empty()) return;
    if (!trail) {
        trail = new Trail, trail->through = true; // no rtl: a place on the screen is a place on the screen
        trail->mon = MonitorFromPoint(p[0], MONITOR_DEFAULTTONEAREST), trail->s = dpi_of(trail->mon), trail->create(true);
    }
    trail->p = p, trail->way = way, trail->lost = lost, trail->lay(), trail->touch();
    if (!trail->shown) trail->show(false), SetWindowPos(trail->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
static void finished(HWND w, const string& way, bool lost) {
    if (trail) trail->hide(true), trail = nullptr;
    if (lost || way.empty()) return;
    App a = act_of(way);
    if (a.target.empty()) return;
    target = IsWindow(w) ? w : nullptr;
    act_go(a);
    target = nullptr;
}

// ================================================================ what can be done with a window
static bool a_window(HWND h) {
    wchar_t c[32]{};
    if (!h || !IsWindow(h) || !GetClassNameW(h, c, 32)) return false;
    for (const wchar_t* k : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) if (!wcscmp(c, k)) return false;
    return wcsncmp(c, L"Barq", 4) != 0;
}
static std::function<void()> then_;
static void when_free(std::function<void()> f) { // the keys of a shortcut are still down: with them it would be another one
    then_ = std::move(f);
    SetTimer(host, T_FREE, 15, [](HWND h, UINT, UINT_PTR i, DWORD) {
        static int n = 0;
        bool held = false;
#ifndef BARQ_PROF
        for (int k : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN}) held |= GetAsyncKeyState(k) < 0;
#endif
        if (held && ++n < 130) return;
        KillTimer(h, i), n = 0;
        auto f = std::move(then_);
        then_ = nullptr;
        if (!held && f) f();
    });
}
bool strokes_go(const wstring& w) {
    static const wchar_t* const all[] = {L"wback", L"wnext", L"wfresh", L"wmax", L"wmin", L"wclose", L"wtab", L"wuntab", L"wtabnext", L"wtabprev"};
    if (std::none_of(std::begin(all), std::end(all), [&](auto* a) { return w == a; })) return false;
    HWND h = target ? target : fg;
    if (only_said(w) || !a_window(h)) return true;
    LONG st = GetWindowLongW(h, GWL_STYLE);
    if (w == L"wclose") PostMessageW(h, WM_SYSCOMMAND, SC_CLOSE, 0);
    else if (w == L"wmin") { if (st & WS_MINIMIZEBOX) ShowWindowAsync(h, SW_MINIMIZE); }
    else if (w == L"wmax") { if (st & WS_MAXIMIZEBOX) ShowWindowAsync(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE); }
    else {
        if (GetForegroundWindow() != h) activate(h);
        when_free([w, h] {
            if (GetForegroundWindow() != h) return; // the keys would reach another one
            if (w == L"wback") send_keys({VK_MENU, VK_LEFT});
            else if (w == L"wnext") send_keys({VK_MENU, VK_RIGHT});
            else if (w == L"wfresh") send_keys({VK_F5});
            else if (w == L"wtab") send_keys({VK_CONTROL, 'W'});
            else if (w == L"wuntab") send_keys({VK_CONTROL, VK_SHIFT, 'T'});
            else if (w == L"wtabnext") send_keys({VK_CONTROL, VK_TAB});
            else send_keys({VK_CONTROL, VK_SHIFT, VK_TAB});
        });
    }
    return true;
}

// ================================================================ the hook
namespace { enum { IDLE, DOWN_, DRAWS, THEIRS }; } // THEIRS: the program has the button
static std::atomic<bool> resting{false};
static std::mutex gate;
static vector<wstring> leave;               // programs that need the right button themselves
static DWORD hook_thread = 0;
static HANDLE hook_ended = nullptr;
struct Drawn { vector<POINT> p; string way; bool lost = false; };
static Drawn on_way;                        // handed to the painting; behind the gate
static std::atomic<bool> told{false};
static thread_local int state = IDLE;
static thread_local Stroke now_;
static thread_local vector<POINT> line_;
static thread_local HWND under = nullptr;
static thread_local int unit_ = 26;
static thread_local UINT_PTR wait_ = 0;

static bool known(const wstring& exe) {     // these turn and move things with the right button
    for (const wchar_t* k : {L"blender.exe", L"unity.exe", L"unrealeditor.exe", L"3dsmax.exe", L"maya.exe", L"cinema 4d.exe", L"zbrush.exe", L"acad.exe", L"sldworks.exe", L"sketchup.exe", L"godot.exe", L"robloxstudiobeta.exe",
                             L"mstsc.exe", L"vmware.exe", L"vmconnect.exe", L"virtualboxvm.exe", L"anydesk.exe", L"teamviewer.exe", L"parsecd.exe"}) if (exe == k) return true;
    return false;
}
static bool higher(HWND h) {
    DWORD pid = 0, got = 0;
    GetWindowThreadProcessId(h, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid), t = nullptr;
    TOKEN_ELEVATION e{1};
    bool ok = p && OpenProcessToken(p, TOKEN_QUERY, &t) && GetTokenInformation(t, TokenElevation, &e, sizeof e, &got);
    if (t) CloseHandle(t);
    if (p) CloseHandle(p);
    return !ok || e.TokenIsElevated;
}
bool win_higher(HWND h) { return higher(h); }
static bool theirs(HWND h) {
    wchar_t c[32]{};
    if (!h || !GetClassNameW(h, c, 32) || !wcsncmp(c, L"Barq", 4)) return true;
    if (higher(h)) return true;             // of an administrator: Windows would not take the click back from us
    wstring p = lower(window_path(h));
    if (p.empty()) return true;
    wstring n = p.substr(p.find_last_of(L'\\') + 1);
    if (known(n)) return true;
    std::lock_guard g(gate);
    return std::find(leave.begin(), leave.end(), n) != leave.end();
}
static void press(bool down, bool up) {     // the right button, as if the hook had never been there
    bool other = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    INPUT i[2]{};
    int n = 0;
    for (int k = 0; k < 2; ++k) {
        if (k ? !up : !down) continue;
        i[n].type = INPUT_MOUSE, i[n].mi.dwExtraInfo = OURS;
        i[n++].mi.dwFlags = k ? other ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_RIGHTUP : other ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_RIGHTDOWN;
    }
    SendInput(n, i, sizeof *i);
}
static void tell() {
    { std::lock_guard g(gate); on_way = {line_, now_.way, now_.lost}; }
    if (!told.exchange(true)) ui([] {
        told = false;
        Drawn d;
        { std::lock_guard g(gate); d = std::move(on_way), on_way = {}; }
        drawn(d.p, d.way, d.lost);
    });
}
static void no_wait() { if (wait_) KillTimer(nullptr, wait_), wait_ = 0; }
static LRESULT CALLBACK on_mouse(int code, WPARAM w, LPARAM l) {
    auto* m = (MSLLHOOKSTRUCT*)l;
    if (code != HC_ACTION || (w == WM_MOUSEMOVE && (state == IDLE || state == THEIRS))) return CallNextHookEx(nullptr, code, w, l); // nearly always
    if (m->flags & LLMHF_INJECTED) return CallNextHookEx(nullptr, code, w, l);
    if (w == WM_RBUTTONDOWN) {
        state = THEIRS, no_wait();
        if (resting || (m->dwExtraInfo & 0xFFFFFF00) == 0xFF515700) return CallNextHookEx(nullptr, code, w, l); // a game, or a finger
        for (int k : {VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_LBUTTON, VK_MBUTTON}) if (GetAsyncKeyState(k) < 0) return CallNextHookEx(nullptr, code, w, l);
        under = GetAncestor(WindowFromPoint(m->pt), GA_ROOT);
        if (theirs(under)) return CallNextHookEx(nullptr, code, w, l);
        state = DOWN_, now_.start(m->pt), line_.assign(1, m->pt), unit_ = (int)(26 * dpi_of(MonitorFromPoint(m->pt, MONITOR_DEFAULTTONEAREST)));
        wait_ = SetTimer(nullptr, 0, 350, nullptr);
        return 1;
    }
    if (w == WM_RBUTTONUP) {
        int was = state;
        state = IDLE, no_wait();
        if (was != DOWN_ && was != DRAWS) return CallNextHookEx(nullptr, code, w, l);
        if (now_.way.empty()) { PostThreadMessageW(GetCurrentThreadId(), WM_APP + 2, 0, 0); if (was == DOWN_) return 1; } // a click, perhaps with a shaking hand
        ui([h = under, way = now_.way, lost = now_.lost] { finished(h, way, lost); });
        return 1;
    }
    if (w == WM_MOUSEMOVE) {
        POINT p = m->pt;
        if (state == DOWN_ && (std::abs(p.x - now_.from.x) > unit_ / 2 || std::abs(p.y - now_.from.y) > unit_ / 2)) state = DRAWS, no_wait();
        if (state == DRAWS) {
            bool more = now_.feed(p, unit_);
            if (POINT q = line_.back(); more || std::abs(p.x - q.x) + std::abs(p.y - q.y) > 5) { if (line_.size() < 1500) line_.push_back(p); tell(); }
        }
    } else if (state == DOWN_ || state == DRAWS) { // another button or the wheel meanwhile: they want something else
        if (state == DRAWS) ui([] { finished(nullptr, "", true); });
        state = THEIRS, no_wait(), PostThreadMessageW(GetCurrentThreadId(), WM_APP + 3, 0, 0);
    }
    return CallNextHookEx(nullptr, code, w, l);
}
static void hook_stop() {
    if (hook_thread) PostThreadMessageW(hook_thread, WM_QUIT, 0, 0);
    if (hook_ended) WaitForSingleObject(hook_ended, 500), CloseHandle(hook_ended);
    hook_thread = 0, hook_ended = nullptr;
}
static bool hook_start() {
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr), end = nullptr;
    hook_ended = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DuplicateHandle(GetCurrentProcess(), hook_ended, GetCurrentProcess(), &end, 0, FALSE, DUPLICATE_SAME_ACCESS);
    static std::atomic<bool> there;
    there = false;
    std::thread([ready, end] { // the mouse never waits for our painting
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        MSG m;
        PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
        hook_thread = GetCurrentThreadId();
        HHOOK k = SetWindowsHookExW(WH_MOUSE_LL, on_mouse, GetModuleHandleW(nullptr), 0);
        there = k != nullptr, SetEvent(ready);
        while (k && GetMessageW(&m, nullptr, 0, 0) > 0) {
            if (m.message == WM_APP + 2) press(true, true);
            if (m.message == WM_APP + 3) press(true, false);
            if (m.message == WM_TIMER && !m.hwnd) { // held still: from here on it is the program's
                no_wait();
                if (state == DOWN_) state = THEIRS, press(true, false);
            }
        }
        if (k) UnhookWindowsHookEx(k);
        if (state == DOWN_) press(true, false); // the button is still down
        SetEvent(end), CloseHandle(end);
    }).detach();
    WaitForSingleObject(ready, 1000), CloseHandle(ready);
    if (!there) hook_stop();
    return there;
}
static void look_around() { resting = play.on || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY)); }
void strokes_sync(bool again) {
    if (demo) return;
    { std::lock_guard g(gate); leave = cfg.list("strokes.not", L"", L'|'); for (auto& n : leave) n = lower(n); }
    if (try_mode || !cfg.b("strokes.on", false)) return hook_stop(); // a second Barq leaves the real mouse alone
    if (again) hook_stop(); // Windows drops a hook without a word when it once had to wait for it
    look_around();
    if (!hook_thread) hook_start();
}
void strokes_tick(bool locked) {
    static bool was = false;
    if (was && !locked) strokes_sync(true);
    was = locked;
    if (hook_thread) look_around();
}
void strokes_end() { hook_stop(), KillTimer(host, T_FREE); }

// ================================================================ the settings
void strokes_rows(Surface& u, Rows& s) {
    s.head(T(L"Strokes with the mouse", L"حركات بالماوس"));
    s.sw(T(L"Hold the right button and move", L"ضل كابس يمين وحرّك"), T(L"An ordinary right click stays as it is. To drag files with the right button, hold it still for a moment first. Off in games.", L"الكليك اليمين العادي بضل زي ما هو. وإذا بدك تسحب ملفات باليمين، ثبّت الماوس لحظة قبل. بتوقف بالألعاب."), "strokes.on", false);
    if (!cfg.b("strokes.on", false)) return;
    for (int i = 0; i < (int)std::size(ways); ++i) {
        auto& w = ways[i];
        App a = act_of(w.id);
        string k = string("strokes.") + w.id;
        wstring n = a.target.empty() ? wstring(T(L"Nothing", L"ولا إشي")) : act_name(a);
        Rc r = s.row(wstring(L"      ") + T(w.en, w.arb), L"", 52, 400);
        float ax = u.rtl ? u.W() - r.x - 28 : r.x + 28; // left stays left
        u.pic({0, r.y, u.W(), r.h}, u.W(), [&](Pic& g) { Trail::arrow(g, w.id, ax, r.h / 2, w.id[1] ? 11.f : 16.f, th.accent); });
        float bw = std::min(210.f, u.tw(n, 13, 600) + 34);
        if (!a.target.empty()) u.iconbtn(id("stx", i), {r.r() - bw - 88, r.cy() - 16, 32, 32}, 0xE711, [k] { cfg.set(k.c_str(), wstring()); }, T(L"Do nothing", L"ولا إشي"), 11);
        if (!a.target.empty()) act_icon(u, a, {r.r() - bw - 46, r.cy() - 10, 20, 20}, th.dim);
        u.button(id("stb", i), {r.r() - bw - 12, r.cy() - 17, bw, 34}, 0, n, [k, a, t = wstring(T(w.en, w.arb))] {
            act_ask(ASK_WHAT, t, {}, a, [k](const Combo&, const App& b) { cfg.set(k.c_str(), apps_write({b})); });
        });
    }
    s.sw(T(L"Show the line and the name", L"اعرض الخط والاسم"), T(L"While you draw, what will happen is written there", L"وإنت بتحرّك، بيبين شو رح يصير"), "strokes.show", true);
    auto no = cfg.list("strokes.not", L"", L'|');
    for (size_t i = 0; i < no.size(); ++i) s.drop_row(id("stnot", i), T(L"Not in: ", L"مش بـ: ") + no[i], L"", 0xE7ED, [no, i]() mutable { no.erase(no.begin() + i), cfg.setlist("strokes.not", no, L'|'); });
    if (no.size() < 30) u.button(id("stadd"), {s.x, s.y + 2, 260, 36}, 0xE710, T(L"Leave a program alone", L"استثني برنامج"), [] {
        wins_refresh();
        vector<wstring> f;
        vector<std::pair<int, wstring>> v;
        for (auto& w : wins) {
            wstring p = lower(window_path(w.h)), n = p.substr(p.find_last_of(L'\\') + 1);
            if (n.empty() || std::find(f.begin(), f.end(), n) != f.end()) continue;
            f.push_back(n), v.push_back({(int)f.size(), app_name(w)});
        }
        POINT p;
        GetCursorPos(&p);
        if (v.empty()) return;
        if (int r = popup(host, p, v)) { auto l = cfg.list("strokes.not", L"", L'|'); if (std::find(l.begin(), l.end(), f[r - 1]) == l.end()) l.push_back(f[r - 1]), cfg.setlist("strokes.not", l, L'|'); }
    });
    s.y += 46;
    u.text(T(L"3D programs and remote desktops need the right button themselves, so they are left alone already.", L"برامج الـ3D وسطح المكتب البعيد بتحتاج الزر اليمين لحالها، فهي مستثناة من الأصل."), {s.x + 4, s.y, s.w - 8, 38}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 42;
}

static string trace(std::initializer_list<POINT> to, int unit, bool& lost) { // in straight pieces, dot by dot
    Stroke s;
    POINT p = *to.begin();
    s.start(p);
    for (auto& q : to) {
        int n = std::max(std::abs(q.x - p.x), std::abs(q.y - p.y));
        for (int i = 1; i <= n; ++i) s.feed({p.x + (q.x - p.x) * i / n, p.y + (q.y - p.y) * i / n}, unit);
        p = q;
    }
    lost = s.lost;
    return s.way;
}
bool selftest_strokes() {
    bool lost = false, ok = true;
    for (int u : {26, 39, 52}) {
        auto is = [&](std::initializer_list<POINT> to, const char* w) { return trace(to, u, lost) == w && !lost; };
        ok &= is({{0, 0}, {-300, 20}}, "L") && is({{0, 0}, {300, -40}}, "R") && is({{0, 0}, {-30, -300}}, "U") && is({{500, 90}, {520, 400}}, "D");
        ok &= is({{0, 0}, {10, 250}, {260, 240}}, "DR") && is({{0, 0}, {10, 250}, {-240, 260}}, "DL") && is({{0, 0}, {0, -250}, {250, -250}}, "UR") && is({{0, 0}, {0, -250}, {-250, -250}}, "UL");
        ok &= is({{0, 0}, {8, 6}}, "") && is({{0, 0}, {0, 0}}, "");
        trace({{0, 0}, {250, 0}, {250, 250}, {0, 250}}, u, lost), ok &= lost;
    }
    auto was = cfg.v;
    cfg.v.erase("strokes.L"), ok &= act_of("L").target == L"barq:wback" && act_of("UL").target.empty() && act_of("RL").target.empty();
    cfg.v["strokes.L"] = L"", ok &= act_of("L").target.empty();
    cfg.v = was;
    return ok && known(L"blender.exe") && !known(L"chrome.exe");
}
#ifdef BARQ_PROF
void test_strokes(int n) { // 0 to 7: that stroke on the screen, 100 more: it ends there too; 200: a hook where nobody is, for a moment
    if (n >= 200) {
        LARGE_INTEGER f, a, b;
        QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a);
        bool on = hook_start();
        hook_stop(), QueryPerformanceCounter(&b);
        write_file(data_dir() + L"\\strokes.txt", utf8(fmt(L"hook %d, %.1f ms", on, (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart)));
        return;
    }
    Stroke s;
    vector<POINT> p{{600, 500}};
    s.start(p[0]);
    for (const char* c = ways[n % 8].id; *c; ++c) for (int i = 0; i < 30; ++i) { POINT q = p.back(); q.x += *c == 'R' ? 7 : *c == 'L' ? -7 : (i % 3) - 1, q.y += *c == 'D' ? 7 : *c == 'U' ? -7 : (i % 3) - 1, p.push_back(q), s.feed(q, 26); }
    drawn(p, s.way, s.lost);
    if (n >= 100) finished(fg, s.way, s.lost);
}
#endif
