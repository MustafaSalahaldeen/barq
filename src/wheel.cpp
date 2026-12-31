// The quick wheel: a shortcut shows up to eight places around the mouse. One chooses by the direction the mouse
// goes, with letting go of the keys or with a click. It never takes the keyboard away from the program in front.
#include "core.h"

static constexpr UINT_PTR T_WHEEL = 240;
enum { HK_WHEEL = 240, HK_ESC = 242, HK_ESC2 = 243 };
static constexpr float R = 158, HOLE = 46, PLACE = 104; // the glass, the middle, and where the places stand
static constexpr float PI2 = 6.2831853f;

// ================================================================ the places
static vector<App> usual() { // what every PC has
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    wstring d = w, dl = demo ? L"C:\\Downloads" : downloads_dir();
    auto exe = [](const wstring& n, const wstring& f) { return App{n, f, L"", lower(f), L""}; };
    auto act = [](const wchar_t* t) { return App{L"", t, L"", t, L""}; };
    return {exe(T(L"Files", L"الملفات"), d + L"\\explorer.exe"), act(L"barq:shot"), act(L"barq:clip"), exe(T(L"Calculator", L"الحاسبة"), d + L"\\System32\\calc.exe"),
            act(L"barq:desktop"), {T(L"Downloads", L"التنزيلات"), dl, L"", L"", L""}, act(L"barq:play"), act(L"barq:quick")};
}
vector<App> wheel_items() {
    if (!cfg.v.count("wheel.items")) return usual();
    auto v = apps_read(cfg.s("wheel.items"));
    if (v.size() > 8) v.resize(8);
    return v;
}
static void keep(const vector<App>& v) { cfg.set("wheel.items", apps_write(v)); }

// Which place lies in that direction: 0 is at the top, then clockwise. -1: the middle, or too far away for a click.
static int place_at(float dx, float dy, int n, float far_) {
    float d = std::sqrt(dx * dx + dy * dy);
    if (n < 1 || d < HOLE || (far_ > 0 && d > far_)) return -1;
    float a = std::atan2(dx, -dy) / PI2 * n;
    return ((int)std::lround(a) % n + n) % n;
}
// The whole wheel stays on the screen.
static POINT centre_in(POINT p, const RECT& r, int half) {
    auto in = [half](LONG v, LONG a, LONG b) { return b - a < 2 * half ? (a + b) / 2 : std::clamp(v, a + half, b - half); };
    return {in(p.x, r.left, r.right), in(p.y, r.top, r.bottom)};
}

// Painted by the wheel and by the settings. k: how large, grown: 0 to 1 while it opens
static void draw(Surface& u, uint64_t key, float cx, float cy, float k, const vector<App>& v, int at, float grown, const wstring& mid, bool plus) {
    const int n = plus ? 8 : std::max(1, (int)v.size());
    auto spot = [&](float ang, float r) { float x = cx + r * sinf(ang); return P2{u.rtl ? 2 * cx - x : x, cy - r * cosf(ang)}; }; // left stays left
    // the piece towards the chosen place
    float on = u.to(key ^ 11, at >= 0 ? 1.f : 0.f, 26);
    static std::map<uint64_t, float> last; // it turns the short way round
    float& dir = last[key];
    if (at >= 0) { float want = (float)at / n; dir += (want - dir) - std::round(want - dir); }
    float turn = u.to(key ^ 12, dir, on < .1f ? 400.f : 30.f) * PI2;
    if (on > .02f && grown > .3f) {
        float half = std::min(PI2 / n, PI2 / 5) / 2 - .02f, in_ = (HOLE + 6) * k, out = (R - 6) * k;
        vector<P2> slice; // of a ring
        auto at_ = [&](float a, float r) { P2 q = spot(a, r); slice.push_back({u.rtl ? u.W() - q.x : q.x, q.y}); };
        for (int i = 0; i <= 24; ++i) at_(turn - half + half * i / 12, out);
        for (int i = 24; i >= 0; --i) at_(turn - half + half * i / 12, in_);
        u.pic({0, 0, u.W(), u.H()}, u.W(), [&](Pic& p) { p.shape(slice, fade(th.accent, (th.light ? .20f : .22f) * on), false); });
    }
    for (int i = 0; i < n; ++i) {
        float g = std::clamp(grown * 1.5f - i * .5f / n, 0.f, 1.f), o = u.to(id("wsp", key + i), i == at ? 1.f : 0.f, 30, .75f);
        P2 q = spot(PI2 * i / n, PLACE * k * (.55f + .45f * g));
        float z = (52 + 8 * o) * k * (.6f + .4f * g);
        Rc c{q.x - z / 2, q.y - z / 2, z, z};
        bool there = i < (int)v.size();
        u.fill(c, z / 2, fade(mix(mix(th.fill, th.fill2, .5f), th.accent, std::clamp(o, 0.f, 1.f)), g));
        if (!there) { u.stroke(c, z / 2, fade(th.line, g)), u.glyph(0xE710, c, z * .28f, fade(o > .5f ? th.on_accent : th.dim, g)); continue; }
        float s = z * .48f;
        act_icon(u, v[i], {c.cx() - s / 2, c.cy() - s / 2, s, s}, mix(th.text, th.on_accent, std::clamp(o, 0.f, 1.f)), g);
    }
    Rc m{cx - HOLE * k + 3, cy - HOLE * k + 3, 2 * HOLE * k - 6, 2 * HOLE * k - 6};
    if (mid.empty()) u.glyph(0xE711, m, 15 * k, fade(th.dim, grown));
    else u.text(mid, m.in(2 * k, 6 * k), 12.5f * k, fade(th.text, grown), CENTER, 650, TF_WRAP);
}

// ================================================================ the wheel
#ifdef BARQ_PROF
static POINT fake{};            // tests say where the mouse is and whether the keys are down: the real ones belong to the user
static bool fake_down = false, fake_click = false;
static POINT mouse() { return fake; }
static bool down(int) { return fake_down; }
static bool clicked() { return fake_click; }
static void mouse_to(POINT p) { fake = p; }
#else
static POINT mouse() { POINT p; GetCursorPos(&p); return p; }
static bool down(int k) { return GetAsyncKeyState(k) < 0; }
static bool clicked() { return GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0; }
static void mouse_to(POINT p) { SetCursorPos(p.x, p.y); }
#endif
namespace {
struct Wheel : Surface {
    vector<App> v = wheel_items();
    int at = -1;
    bool held_ = false, pressed = false;
    ULONGLONG since = GetTickCount64();
    POINT c{};
    ~Wheel();
    void closed() override { dead = true; }
    void look() { // where the mouse points
        POINT p = mouse();
        int n = place_at((p.x - c.x) / s, (p.y - c.y) / s, (int)v.size(), held_ ? 0.f : R + 34);
        if (n == at) return;
        at = n, touch();
        if (at >= 0) tone(TONE_WHEEL);
    }
    void paint() override {
        float g = std::clamp(to(id("grown"), 1, 20), 0.f, 1.f);
        Rc r{W() / 2 - R, H() / 2 - R, 2 * R, 2 * R};
        shadow(r, R, 16, .12f), glass(r, R, .30f);
        fill(Rc{W() / 2 - HOLE, H() / 2 - HOLE, 2 * HOLE, 2 * HOLE}, HOLE, fade(th.tint, .55f)), stroke(Rc{W() / 2 - HOLE, H() / 2 - HOLE, 2 * HOLE, 2 * HOLE}, HOLE, th.line);
        draw(*this, id("wheel"), W() / 2, H() / 2, 1, v, at, g, at >= 0 ? act_name(v[at]) : v.empty() ? wstring(T(L"Nothing here yet", L"لسا فاضي")) : L"", false);
        hit(id("all"), r, [this](const Ev& e) { finish(e.kind == CLICK); }, CLICK | RCLICK | MCLICK);
    }
    void finish(bool go);
};
}
static Wheel* disc = nullptr;
static UINT main_key = 'Q';
Wheel::~Wheel() { if (disc == this) disc = nullptr; }
static void esc_take(bool on) { // Esc is ours only as long as the wheel is there
    UnregisterHotKey(host, HK_ESC), UnregisterHotKey(host, HK_ESC2);
    if (on && keys_ours()) RegisterHotKey(host, HK_ESC, 0, VK_ESCAPE), RegisterHotKey(host, HK_ESC2, combo_read(cfg.s("wheel.key", L"CA:81")).mods, VK_ESCAPE);
}
void Wheel::finish(bool go) {
    if (closing || !shown) return;
    if (go) look();
    App a = go && at >= 0 ? v[at] : App{};
    bool none = go && v.empty();
    KillTimer(host, T_WHEEL), esc_take(false), hide(true);
    if (disc == this) disc = nullptr;
    if (none) settings_open(L"panels");
    else if (!a.target.empty()) ui([a] { act_go(a); }); // it is on its way out by then
}
static void wheel_look(HWND, UINT, UINT_PTR, DWORD) {
    if (!disc) { KillTimer(host, T_WHEEL); return; }
    auto& w = *disc;
    w.look();
    if (w.held_ && !down(main_key)) { // let go: choose, or stay for a click if it was only a tap
        w.held_ = false;
        if (w.at >= 0) return w.finish(true);
        w.look();
    }
    bool b = clicked();
    if (b && !w.pressed) { // beside the wheel: away with it. A click on it comes to the wheel itself
        POINT p = mouse();
        float dx = (p.x - w.c.x) / w.s, dy = (p.y - w.c.y) / w.s;
        if (dx * dx + dy * dy > R * R) return w.finish(false);
    }
    w.pressed = b;
    if (GetTickCount64() - w.since > 20000 && !w.held_) w.finish(false); // forgotten
}
void wheel_open(bool held) {
    if (disc) return disc->finish(false);
    tip_hide();
    auto* w = new Wheel;
    POINT p = mouse();
    w->mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(w->mon, &mi);
    const RECT& m = mi.rcMonitor;
    const float half = R + 18;
    w->s = std::min(dpi_of(w->mon), std::min(m.right - m.left, m.bottom - m.top) / (2 * half)), w->rtl = ar;
    int px_ = (int)std::lround(2 * half * w->s);
    w->c = centre_in(p, m, px_ / 2);
    if (w->c.x != p.x || w->c.y != p.y) mouse_to(w->c); // at an edge the mouse comes along, or half of the directions could not be reached
    w->create(true), w->place(w->c.x - px_ / 2, w->c.y - px_ / 2, px_, px_);
    w->held_ = held && down(main_key), w->pressed = clicked();
    w->set_to(id("grown"), cfg.b("look.motion", true) ? 0.f : 1.f);
    disc = w, esc_take(true);
    w->show(true);
    SetWindowPos(w->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(host, T_WHEEL, 12, wheel_look);
}
void wheel_esc() { if (disc) disc->finish(false); }

static bool key_free = true;
bool wheel_key_free() { return key_free; }
void wheel_keys() {
    UnregisterHotKey(host, HK_WHEEL), key_free = true;
    Combo c = combo_read(cfg.s("wheel.key", L"CA:81"));
    if (!keys_ours() || !cfg.b("wheel.on", true) || combo_bad(c)) return;
    main_key = c.vk, key_free = RegisterHotKey(host, HK_WHEEL, c.mods | MOD_NOREPEAT, c.vk);
}

// ================================================================ the settings
static int chosen = 0; // the place that is being changed
static void change(int i) {
    auto v = wheel_items();
    act_ask(ASK_WHAT, T(L"What goes here?", L"شو نحط هون؟"), {}, i < (int)v.size() ? v[i] : App{}, [i](const Combo&, const App& a) {
        auto v = wheel_items();
        if (i < (int)v.size()) v[i] = a; else if (v.size() < 8) v.push_back(a), chosen = (int)v.size() - 1;
        keep(v);
    });
}
void wheel_rows(Surface& u, Rows& s) {
    s.sw(T(L"Quick wheel at the mouse", L"دولاب سريع عند الماوس"), T(L"Hold the keys, move towards a place and let go. Or tap them and click.", L"ضل كابس عالأزرار، حرّك لجهة اللي بدك إياه واترك. أو اكبسهم مرة واختار بالماوس."), "wheel.on", true);
    if (!cfg.b("wheel.on", true)) return;
    Combo c = combo_read(cfg.s("wheel.key", L"CA:81"));
    Rc r = s.row(T(L"Its shortcut", L"اختصاره"), key_free ? L"" : T(L"Another program has it: choose another one", L"برنامج ثاني ماخذه، اختار غيره"), 58, 330);
    float cw = combo_caps(u, 0, 0, c, 13, 1, false);
    combo_caps(u, r.r() - 138 - cw, r.cy(), c, 13);
    u.button(id("wkey"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Change", L"تغيير"), [c] {
        act_ask(ASK_KEYS, T(L"Shortcut for the wheel", L"اختصار الدولاب"), c, {}, [](const Combo& n, const App&) { cfg.set("wheel.key", combo_write(n)); });
    });
    auto v = wheel_items();
    const float k = .82f, big = 2 * R * k + 28;
    Rc b{s.x, s.y, s.w, big};
    u.fill(b, 14 * th.radius, th.fill);
    float cx = b.x + 14 + R * k, cy = b.cy();
    u.fill({cx - R * k, cy - R * k, 2 * R * k, 2 * R * k}, R * k, th.fill);
    chosen = std::clamp(chosen, 0, std::min(7, (int)v.size()));
    draw(u, id("wset"), cx, cy, k, v, chosen, 1, std::to_wstring(chosen + 1), true);
    for (int i = 0; i < 8; ++i) {
        float a = PI2 * i / 8, x = cx + (u.rtl ? -1 : 1) * PLACE * k * sinf(a), y = cy - PLACE * k * cosf(a);
        bool add = i >= (int)v.size();
        u.hit(id("wpl", i), {x - 24, y - 24, 48, 48}, [i, add, n = (int)v.size()](const Ev&) { if (add) chosen = n, change(n); else chosen = i; }, CLICK, add ? wstring(T(L"Add something", L"أضف إشي")) : act_name(v[i]));
    }
    float tx = cx + R * k + 26, tw_ = b.r() - tx - 16, y = b.cy() - 92;
    bool there = chosen < (int)v.size();
    if (there) act_icon(u, v[chosen], {tx, y, 30, 30}, th.accent);
    u.text(there ? act_name(v[chosen]) : T(L"An empty place", L"مكان فاضي"), {tx + (there ? 42 : 0), y - 2, tw_ - 42, 32}, 16, th.text, LEFT, 650), y += 46;
    u.button(id("wch"), {tx, y, std::min(tw_, 220.f), 38}, there ? 0xE70F : 0xE710, there ? T(L"Something else here", L"بدّله بإشي ثاني") : T(L"Choose something", L"اختار إشي"), [i = chosen] { change(i); }, true), y += 46;
    if (there) {
        auto swap_ = [v](int d) mutable { int n = (int)v.size(), t = (chosen + d + n) % n; std::swap(v[chosen], v[t]), chosen = t, keep(v); };
        float bw = (std::min(tw_, 220.f) - 8) / 2;
        for (float x : {tx, tx + bw + 8}) u.fill({x, y, bw, 34}, 10 * th.radius, th.fill);
        u.iconbtn(id("wl"), {tx, y, bw, 34}, 0xE7A7, [swap_]() mutable { swap_(-1); }, T(L"One place back", L"مكان لورا"), 14), u.iconbtn(id("wr"), {tx + bw + 8, y, bw, 34}, 0xE7A6, [swap_]() mutable { swap_(1); }, T(L"One place on", L"مكان لقدام"), 14), y += 42;
        u.button(id("wdel"), {tx, y, std::min(tw_, 220.f), 34}, 0xE74D, T(L"Take it out", L"شيله من الدولاب"), [v]() mutable { v.erase(v.begin() + chosen), keep(v); }), y += 42;
    }
    if (cfg.v.count("wheel.items")) u.button(id("wdef"), {tx, y, std::min(tw_, 220.f), 34}, 0xE7A7, T(L"The usual ones back", L"رجّع الأصليين"), [] { cfg.v.erase("wheel.items"), cfg.dirty = true, chosen = 0, config_changed("wheel.items"); });
    s.y += big + 8;
}

bool selftest_wheel() {
    bool ok = place_at(0, -90, 8, 0) == 0 && place_at(90, 0, 8, 0) == 2 && place_at(0, 90, 8, 0) == 4 && place_at(-90, 0, 8, 0) == 6 && place_at(64, -64, 8, 0) == 1 && place_at(-64, -64, 8, 0) == 7;
    ok &= place_at(10, 10, 8, 0) == -1 && place_at(0, 0, 8, 0) == -1 && place_at(900, 0, 8, 0) == 2 && place_at(900, 0, 8, 190) == -1 && place_at(90, 0, 0, 0) == -1 && place_at(5, 90, 1, 0) == 0;
    for (int n = 2; n <= 8; ++n) for (int d = 0; d < 3600; ++d) { // every direction belongs to the place that is nearest to it
        float a = d * PI2 / 3600, best = 9;
        int i = place_at(100 * sinf(a), -100 * cosf(a), n, 0), near_ = -1;
        for (int j = 0; j < n; ++j) if (float e = std::abs(std::remainder(a - j * PI2 / n, PI2)); e < best - 1e-4f) best = e, near_ = j;
        ok &= i == near_ || std::abs(best - PI2 / n / 2) < 1e-3f;
    }
    // at every edge of every screen the whole wheel can be seen, also on an upright one left of the main one
    for (RECT r : {RECT{0, 0, 1920, 1080}, RECT{-1080, -400, 0, 1520}, RECT{1920, 200, 3360, 1100}, RECT{0, 0, 300, 2000}})
        for (LONG x : {r.left, (r.left + r.right) / 2, r.right - 1}) for (LONG y : {r.top, (r.top + r.bottom) / 2, r.bottom - 1}) {
            int h = std::min(176L, std::min(r.right - r.left, r.bottom - r.top) / 2);
            POINT c = centre_in({x, y}, r, h);
            ok &= c.x - h >= r.left && c.x + h <= r.right && c.y - h >= r.top && c.y + h <= r.bottom;
        }
    auto was = cfg.v;
    cfg.v.erase("wheel.items");
    ok &= wheel_items().size() == 8 && PathFileExistsW(wheel_items()[0].target.c_str()) && PathFileExistsW(wheel_items()[3].target.c_str());
    cfg.v["wheel.items"] = L"", ok &= wheel_items().empty();
    cfg.v["wheel.items"] = apps_write(vector<App>(11, App{L"a", L"barq:shot", L"", L"", L""})), ok &= wheel_items().size() == 8;
    cfg.v = was;
    return ok;
}
#ifdef BARQ_PROF
void test_wheel(WPARAM w, LPARAM l) { // 0 the mouse is there, 1 keys down or up, 2 opens, 3 a click, 4 Esc
    if (w == 0) fake = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    if (w == 1) fake_down = l != 0;
    if (w == 2) wheel_open(l != 0);
    if (w == 3) fake_click = l != 0;
    if (w == 4) wheel_esc();
    if (w == 5) write_file(data_dir() + L"\\wheel.txt", disc ? utf8(fmt(L"at %d held %d centre %d,%d window %d,%d %dx%d s %.2f", disc->at, disc->held_, disc->c.x, disc->c.y, disc->px, disc->py, disc->pw, disc->ph, disc->s)) : string("closed"));
}
#endif
