// The seasons: a few small things that hang under the bar and stand on the dock for as long as one lasts, and are
// gone by themselves afterwards. What hangs lies behind all windows, what stands on the dock leaves as soon as a
// window reaches it; no click ever stops at them. They are painted once and then cost nothing.
#include "core.h"

HWND dock_of(HMONITOR m, RECT* r); // pets.cpp
static const float PI = 3.14159265f;
enum { NONE, RAMADAN, FITR, ADHA, WINTER, SPRING, KINDS };
static const char* const keys[] = {"", "season.ramadan", "season.fitr", "season.adha", "season.winter", "season.spring"};
static int season_of(const SYSTEMTIME& d, const Hijri& h, const bool on[KINDS], bool south = false) { // the first one that is wanted
    if (h.m == 9 && on[RAMADAN]) return RAMADAN;
    if (h.m == 10 && h.d <= 3 && on[FITR]) return FITR;
    if (h.m == 12 && h.d >= 10 && h.d <= 13 && on[ADHA]) return ADHA;
    int m = south ? (d.wMonth + 5) % 12 + 1 : d.wMonth;
    if ((m == 12 || m < 3) && on[WINTER]) return WINTER;
    return m >= 3 && m < 6 && on[SPRING] ? SPRING : NONE;
}
static int trying = 0;
static ULONGLONG try_until = 0;
static int now_() {
    if (try_until) return trying;
    if (!cfg.b("season.on", false) || demo) return NONE;
    static int at = 0, was = 0, cfg_was = -1;
    bool on[KINDS]{};
    int c = (int)cfg.f("hijri.shift", 0) + 8, day = day_stamp(today());
    for (int i = 1; i < KINDS; ++i) on[i] = cfg.b(keys[i], true), c = c * 2 + on[i];
    if (day != at || c != cfg_was) at = day, cfg_was = c, was = season_of(today(), hijri_of(today()), on, cfg.f("weather.lat", 30) < 0); // the calendar is asked once a day
    return was;
}
void season_theme() { // Ramadan is warm; only where the colour follows the wallpaper anyway
    if (cfg.s("look.accent", L"auto") == L"auto" && cfg.b("season.colour", true) && now_() == RAMADAN) th.accent = rgb(0xf2b65a);
}

// ================================================================ what they look like; around 0, 0
static void crescent(Pic& p, float x, float y, float r, Col c, float deg = -24) {
    p.push(x, y, 1, 1, deg);
    vector<P2> v; // the outer edge there, the inner one back
    for (int i = 0; i <= 16; ++i) { float a = (52 + i * 16) * PI / 180; v.push_back({cosf(a) * r, sinf(a) * r}); }
    for (int i = 15; i > 0; --i) { float a = (63 + i * 14.6f) * PI / 180; v.push_back({r * .36f + cosf(a) * r * .80f, sinf(a) * r * .80f}); }
    p.shape(v, c), p.pop();
}
static void star(Pic& p, float x, float y, float r, Col c, float deg = 0) {
    vector<P2> v;
    for (int i = 0; i < 10; ++i) { float a = (i * 36 + deg) * PI / 180, q = i % 2 ? r * .45f : r; v.push_back({x + sinf(a) * q, y - cosf(a) * q}); }
    p.shape(v, c, false);
}
static void lantern(Pic& p, float x, float y, float z, unsigned glass) { // y: where it is held; 40 units high
    Col gold = rgb(0xe7b04a), dark = rgb(0xa8742a), g = rgb(glass);
    p.push(x, y, z, z);
    p.glow(0, 22, 26, rgb(0xffc864, .42f));
    p.ell(0, 2.4f, 2.6f, 2.6f, dark), p.ell(0, 2.4f, 1.3f, 1.3f, rgb(0x3a2508));
    p.shape({{-7, 12}, {-5, 7}, {0, 4}, {5, 7}, {7, 12}}, gold), p.rect({-8.5f, 11, 17, 2.6f}, dark, 1.2f);
    p.shape({{-7.4f, 13.6f}, {7.4f, 13.6f}, {9.4f, 22}, {6.4f, 31.4f}, {-6.4f, 31.4f}, {-9.4f, 22}}, mix(g, rgb(0xfff0b8), .30f), false);
    p.glow(0, 23, 8.5f, rgb(0xfff6cf, .95f));
    for (float q : {-1.f, 1.f}) p.curve({{q * 2.6f, 13.6f}, {q * 3.6f, 22}, {q * 2.4f, 31.4f}}, 1.1f, dark), p.curve({{q * 7.4f, 13.6f}, {q * 9.4f, 22}, {q * 6.4f, 31.4f}}, 1.3f, gold, false);
    p.line(-8.4f, 22, 8.4f, 22, .9f, fade(dark, .8f));
    p.rect({-7.6f, 31, 15.2f, 2.6f}, gold, 1.2f), p.rect({-5.4f, 33.4f, 10.8f, 3}, dark, 1.4f), p.ell(0, 38.4f, 1.6f, 2.2f, gold);
    p.pop();
}
static void flower(Pic& p, float x, float y, float r, unsigned c, unsigned mid = 0xffd34d, int n = 5) {
    for (int i = 0; i < n; ++i) { float a = i * 2 * PI / n - PI / 2; p.ell(x + cosf(a) * r * .62f, y + sinf(a) * r * .62f, r * .46f, r * .46f, rgb(c)); }
    p.ell(x, y, r * .34f, r * .34f, rgb(mid));
}
static void leaf(Pic& p, float x, float y, float l, float deg, unsigned c) { p.push(x, y, 1, 1, deg), p.shape({{0, 0}, {l * .5f, -l * .26f}, {l, 0}, {l * .5f, l * .26f}}, rgb(c)), p.pop(); }
static void sheep(Pic& p, float x, float y, float z) { // y: the floor
    p.push(x, y, z, z);
    for (float q : {-7.f, -2.f, 5.f, 9.f}) p.line(q, -7, q, -1, 2.4f, rgb(0x4a3f3c));
    for (auto& e : {P2{-9, -13}, P2{-4, -17}, P2{3, -18}, P2{9, -15}, P2{10, -10}, P2{3, -9}, P2{-5, -9}}) p.ell(e.x, e.y, 5.8f, 5.2f, rgb(0xf6f1e8));
    p.ell(0, -13, 10, 6, rgb(0xf6f1e8)), p.ell(15, -17, 4.8f, 5.6f, rgb(0x5a4c48), 18), p.ell(10.6f, -18.5f, 3, 1.7f, rgb(0x5a4c48), 28);
    p.ell(13.6f, -21.4f, 3.8f, 2.6f, rgb(0xf6f1e8)), p.ell(16.4f, -18, .9f, 1, rgb(0xffffff));
    p.pop();
}
static void sweet(Pic& p, float x, float y, float r, unsigned c, float deg) {
    p.push(x, y, 1, 1, deg), p.shape({{-r * .8f, 0}, {-r * 2, -r * .7f}, {-r * 2, r * .7f}}, rgb(c), false), p.shape({{r * .8f, 0}, {r * 2, -r * .7f}, {r * 2, r * .7f}}, rgb(c), false);
    p.ell(0, 0, r, r * .86f, rgb(c)), p.curve({{-r * .3f, -r * .8f}, {r * .16f, 0}, {-r * .1f, r * .8f}}, r * .28f, rgb(0xffffff, .75f)), p.pop();
}
static void balloon(Pic& p, float x, float y, float r, unsigned c, float to_x, float to_y) {
    p.curve({{x, y + r * 1.2f}, {(x + to_x) / 2 + 3, (y + to_y) / 2 + r * .5f}, {to_x, to_y}}, 1, rgb(0xffffff, .55f));
    p.shape({{x - 2.4f, y + r * 1.32f}, {x, y + r}, {x + 2.4f, y + r * 1.32f}}, rgb(c), false), p.ell(x, y, r, r * 1.16f, rgb(c)), p.ell(x - r * .34f, y - r * .42f, r * .2f, r * .32f, rgb(0xffffff, .6f), 24);
}

static constexpr float HW = 800, HH = 128, SH_ = 46; // what hangs, how high what stands on the dock is
static void hanging(Pic& p, int k, float top, float a) { // top: the lower edge of the bar; a: how it swings
    float c = HW / 2;
    auto on = [&](float x, float len, float turn, const std::function<void()>& f) { // on a thread, that swings around its upper end
        p.push(x, 0, 1, 1, a * turn), p.line(0, 0, 0, top + len, 1, rgb(0xe9cf94, .55f)), p.push(0, top + len), f(), p.pop(), p.pop();
    };
    if (k == RAMADAN) {
        static const unsigned g[] = {0x2fb6a0, 0xe2574c, 0x4c86e8, 0xf0a03a};
        const float x[] = {58, 150, 262, 330}, l[] = {8, 28, 6, 20}, z[] = {.92f, 1.12f, .8f, .9f};
        for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i) {
            float X = s ? HW - x[i] : x[i];
            if (i == 3) on(X, l[i], 1.2f, [&] { star(p, 0, 8, 7, rgb(0xffd977), 8); });
            else on(X, l[i], i % 2 ? .8f : -1, [&] { lantern(p, 0, 0, z[i], g[(i + s * 2) % 4]); });
        }
        on(204, 14, -.7f, [&] { p.glow(0, 15, 30, rgb(0xffe2a0, .3f)), crescent(p, 0, 15, 14, rgb(0xffdf8e)); });
        on(HW - 204, 6, .7f, [&] { star(p, 0, 9, 9, rgb(0xffdf8e), -6); });
    } else if (k == FITR || k == ADHA) { // small flags on a line
        static const unsigned fi[] = {0xff7aa8, 0xffc94f, 0x5cc8b2, 0x7c93ff, 0xff9559}, ad[] = {0x3fae84, 0xf3e2b6, 0xd9a648, 0x2f8f9d, 0xf6f1e8};
        auto* cs = k == FITR ? fi : ad;
        for (int s = 0; s < 2; ++s) {
            float x0 = s ? c + 30 : 20, w = c - 50;
            auto line_ = [&](float t) { return P2{x0 + w * t, top - 12 + 34 * 4 * t * (1 - t) + a * .8f * sinf(t * PI) * (s ? 1.f : -1.f)}; };
            vector<P2> v;
            for (int i = 0; i <= 14; ++i) v.push_back(line_(i / 14.f));
            p.curve(v, 1.5f, rgb(0xffffff, .75f));
            for (int i = 0; i < 10; ++i) {
                P2 l = line_((i + .16f) / 10), r = line_((i + .84f) / 10);
                float m = (l.x + r.x) / 2 + a * .5f, y = (l.y + r.y) / 2;
                p.shape({l, r, {m, y + 23}}, rgb(cs[(i + s * 2) % 5]), false), p.shape({l, {(l.x + r.x) / 2, y}, {m, y + 23}}, rgb(0xffffff, .16f), false);
            }
        }
        crescent(p, c, top + 26, 15, rgb(0xffdf8e)), star(p, c + 9, top + 23, 5.4f, rgb(0xffdf8e));
        p.line(c, 0, c, top + 11, 1, rgb(0xe9cf94, .5f));
    } else if (k == WINTER) {
        for (int i = 0; i < 9; ++i) {
            static const float x[] = {40, 104, 168, 236, 306, 498, 566, 640, 730}, l[] = {20, 44, 12, 34, 16, 14, 40, 18, 30}, r[] = {8, 11, 6.5f, 9, 7, 8, 10, 6.5f, 9};
            on(x[i], l[i], i % 2 ? .9f : -.7f, [&] { // a flake with six arms
                for (int j = 0; j < 6; ++j) {
                    p.push(0, r[i], 1, 1, j * 60.f + i * 11);
                    for (int o = 0; o < 2; ++o) { Col q = o ? rgb(0xf4faff) : rgb(0x5d86b8, .35f); float w = o ? 1.5f : 3; p.line(0, 0, 0, -r[i], w, q), p.line(0, -r[i] * .56f, r[i] * .3f, -r[i] * .84f, w * .8f, q), p.line(0, -r[i] * .56f, -r[i] * .3f, -r[i] * .84f, w * .8f, q); }
                    p.pop();
                }
            });
        }
    } else if (k == SPRING) { // a green branch with blossoms
        for (int s = 0; s < 2; ++s) {
            p.push(s ? HW : 0, 0, s ? -1.f : 1.f, 1, 0);
            vector<P2> v;
            auto at = [&](float t) { return P2{14 + 330 * t, top - 10 + 30 * sinf(t * PI * .92f) + 7 * sinf(t * 9) + a * .7f * sinf(t * PI)}; };
            for (int i = 0; i <= 16; ++i) v.push_back(at(i / 16.f));
            p.curve(v, 2.6f, rgb(0x5b8f4a));
            for (int i = 0; i < 15; ++i) { P2 q = at((i + .5f) / 15); leaf(p, q.x, q.y, 13.f + i * 7 % 5, i % 2 ? 58.f + i * 3 : -42.f - i * 2, i % 3 ? 0x6fb65a : 0x8fce6d); }
            for (int i = 0; i < 6; ++i) { P2 q = at((i + .7f) / 6.4f); flower(p, q.x, q.y + (i % 2 ? 5 : -2), i % 2 ? 9.f : 7.f, i % 3 == 0 ? 0xffd1e3 : i % 3 == 1 ? 0xffffff : 0xffa9cb); }
            for (int i = 0; i < 3; ++i) { P2 q = at(.2f + i * .3f); float h = 16.f + i * 9 % 14; p.curve({q, {q.x + 2, q.y + h * .5f}, {q.x + a * .4f, q.y + h}}, 1.3f, rgb(0x5b8f4a)), flower(p, q.x + a * .4f, q.y + h + 3, 5.4f, 0xffb7d3); }
            p.pop();
        }
    }
}
static void standing(Pic& p, int k, float w, float y) { // on the edge at y, from 0 to w
    if (k == RAMADAN) {
        lantern(p, 30, y - 37, .96f, 0x2fb6a0), lantern(p, 54, y - 26, .68f, 0xf0a03a);
        lantern(p, w - 30, y - 37, .96f, 0xe2574c), crescent(p, w - 60, y - 12, 11, rgb(0xffdf8e), -16);
    } else if (k == FITR) {
        balloon(p, 26, y - 29, 9, 0xff7aa8, 34, y - 1), balloon(p, 44, y - 33, 9.5f, 0x7c93ff, 36, y - 1), balloon(p, 58, y - 24, 7.5f, 0xffc94f, 38, y - 1);
        sweet(p, w - 26, y - 6, 6, 0xff9559, -14), sweet(p, w - 50, y - 5.5f, 5.4f, 0x5cc8b2, 10), sweet(p, w - 39, y - 14, 5.4f, 0xff7aa8, 24);
    } else if (k == ADHA) {
        sheep(p, 34, y, 1.25f), sheep(p, 66, y, .8f);
        p.push(w, 0, -1, 1), sheep(p, 36, y, 1.1f), p.pop();
    } else if (k == WINTER) { // snow on the edge
        vector<P2> v{{12, y + 2}};
        int n = std::max(6, (int)(w / 34));
        for (int i = 0; i <= n; ++i) { float t = i / (float)n, e = std::min(1.f, std::min(t, 1 - t) * n / 1.6f); v.push_back({12 + (w - 24) * t, y - e * (4.2f + 2 * sinf(i * 1.9f) + 1.2f * sinf(i * 4.3f))}); }
        v.push_back({w - 12, y + 2});
        for (int i = n; i >= 0; --i) { float t = i / (float)n, e = std::min(1.f, std::min(t, 1 - t) * n / 1.6f); v.push_back({12 + (w - 24) * t, y + 1.4f + e * (1.4f + 1.5f * sinf(i * 2.7f))}); }
        auto low = v;
        for (auto& q : low) q.y += 1.2f;
        p.shape(low, rgb(0xa9c6e6, .8f)), p.shape(v, rgb(0xfbfdff));
        float x = w - 40; // somebody was here
        p.ell(x, y - 12, 10.6f, 9.6f, rgb(0xf7fbff)), p.ell(x, y - 26, 7.6f, 7.2f, rgb(0xffffff)), p.curve({{x - 7, y - 20}, {x, y - 17.6f}, {x + 7, y - 20}}, 3.4f, rgb(0xe8505b)), p.line(x + 5, y - 18, x + 7, y - 11, 3.2f, rgb(0xc93f4b));
        p.ell(x - 2.6f, y - 27, 1, 1.2f, rgb(0x2b2f45)), p.ell(x + 2.6f, y - 27, 1, 1.2f, rgb(0x2b2f45)), p.shape({{x - .6f, y - 25.6f}, {x + 7, y - 24}, {x - .4f, y - 23.6f}}, rgb(0xff8b3d), false);
        p.rect({x - 5, y - 41, 10, 8}, rgb(0x2b2f45), 1.5f), p.line(x - 8, y - 33, x + 8, y - 33, 2, rgb(0x2b2f45)), p.ell(x, y - 13, 1, 1, rgb(0x2b2f45)), p.ell(x, y - 9, 1, 1, rgb(0x2b2f45));
    } else if (k == SPRING) { // grass and flowers at both ends
        for (int s = 0; s < 2; ++s) {
            p.push(s ? w : 0, 0, s ? -1.f : 1.f, 1);
            for (int i = 0; i < 17; ++i) { float x = 14 + i * 5.2f, h = 7 + i * 7 % 9 * (1 - i / 26.f); p.curve({{x, y + 1}, {x + (i % 2 ? 1.6f : -1.6f), y - h * .6f}, {x + (i % 3 - 1) * 4.f, y - h}}, 2, rgb(i % 3 ? 0x5fae52 : 0x86cc66)); }
            static const unsigned c[] = {0xe8505b, 0xffffff, 0xff9ec4, 0xffc94f}; // one of them is the poppy of the hills
            for (int i = 0; i < 4; ++i) { float x = 22 + i * 20.f, h = i % 2 ? 17.f : 25.f - i * 2; p.curve({{x, y}, {x + 2, y - h * .5f}, {x + 1, y - h}}, 1.7f, rgb(0x4d9444)), leaf(p, x + 1, y - h * .4f, 8, i % 2 ? -30.f : -150.f, 0x6fb65a), flower(p, x + 1, y - h - 2, i % 2 ? 6.f : 7.4f, c[(i + s) % 4], i == 0 && !s ? 0x2b2326 : 0xffd34d); }
            p.pop();
        }
    }
}

// ================================================================ where they are
namespace {
struct Hang : Surface {
    int k = 0;
    float top = 0;
    void paint() override {
        float a = to(id("swing"), 0, 5.2f, .34f);
        pic({0, 0, W(), H()}, HW, [&](Pic& p) { hanging(p, k, top, a); });
    }
    LRESULT message(UINT m, WPARAM, LPARAM l, bool&) override { if (m == WM_WINDOWPOSCHANGING) if (auto* p = (WINDOWPOS*)l; !(p->flags & SWP_NOZORDER)) p->hwndInsertAfter = HWND_BOTTOM; return 0; }
    void closed() override { dead = true; }
};
struct Sill : Surface {
    int k = 0;
    void paint() override { pic({0, 0, W(), H()}, W(), [&](Pic& p) { standing(p, k, W(), SH_); }); }
    void closed() override {}
};
struct Spot { HMONITOR m; int kind = 0; bool bar = false; Hang* hang = nullptr; Sill* sill = nullptr; };
}
static vector<Spot> spots;
static bool blocked(HMONITOR m, const RECT& r) { // a window reaches there
    for (auto& w : wins) {
        RECT q, both;
        if (w.min || !IsWindowVisible(w.h) || IsIconic(w.h)) continue;
        if (FAILED(DwmGetWindowAttribute(w.h, DWMWA_EXTENDED_FRAME_BOUNDS, &q, sizeof q)) && !GetWindowRect(w.h, &q)) continue;
        if (IntersectRect(&both, &q, &r)) return true;
    }
    for (auto* w : surfaces) if (w->focusable && w->shown && !w->through) { // also one of our own
        RECT q{w->px, w->py, w->px + w->pw, w->py + w->ph}, both;
        if (IntersectRect(&both, &q, &r)) return true;
    }
    return full_screen(m);
}
static void lay(Spot& s) { // what stands on the dock goes where the dock is
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(s.m, &mi);
    RECT d{};
    float z = dpi_of(s.m);
    bool there = s.kind && cfg.b("season.dock", true) && dock_of(s.m, &d) && d.top < mi.rcMonitor.bottom - (int)(20 * z) && d.right - d.left > 230 * z;
    RECT at{d.left, d.top - (int)(SH_ * z), d.right, d.top + (int)(6 * z)}, over{d.left, at.top, d.right, d.top};
    if (there && blocked(s.m, over)) there = false;
    if (!there) { if (s.sill && s.sill->shown) s.sill->hide(); return; }
    if (!s.sill) s.sill = new Sill, s.sill->through = true, s.sill->mon = s.m, s.sill->s = z, s.sill->create(true);
    if (s.sill->k != s.kind) s.sill->k = s.kind, s.sill->touch();
    if (s.sill->px != at.left || s.sill->py != at.top || s.sill->pw != at.right - at.left || s.sill->ph != at.bottom - at.top) s.sill->place(at.left, at.top, at.right - at.left, at.bottom - at.top); // or it would be painted again
    if (!s.sill->shown) s.sill->show(true), SetWindowPos(s.sill->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
void season_dock() { // the dock has moved; it is painting now, so a moment later
    static bool soon = false;
    if (spots.empty() || soon) return;
    soon = true, ui([] { soon = false; for (auto& s : spots) lay(s); });
}
static void drop(Spot& s) {
    if (s.hang) s.hang->hide(true), s.hang = nullptr;
    if (s.sill) s.sill->hide(), s.sill->dead = true, s.sill = nullptr;
}
void season_sync() {
    if (demo) return;
    int k = now_();
    static int was = 0;
    if ((k == RAMADAN) != (was == RAMADAN)) theme_update(), touch_all();
    was = k;
    auto ms = k ? screens_all() : vector<HMONITOR>{};
    if (cfg.s("season.screen", L"all") == L"main" && ms.size() > 1) ms.resize(1);
    for (auto& s : spots) if (std::find(ms.begin(), ms.end(), s.m) == ms.end()) drop(s), s.m = nullptr;
    std::erase_if(spots, [](auto& s) { return !s.m; });
    for (HMONITOR m : ms) {
        auto i = std::find_if(spots.begin(), spots.end(), [&](auto& s) { return s.m == m; });
        if (i == spots.end()) spots.push_back({m}), i = spots.end() - 1;
        Spot& s = *i;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        auto& r = mi.rcMonitor;
        float z = dpi_of(m), top = cfg.b("bar.on", true) ? cfg.f("bar.h", 34) + 12 : 0;
        bool fresh = s.kind != k;
        s.kind = k;
        if (!cfg.b("season.hang", true)) { if (s.hang) s.hang->hide(true), s.hang = nullptr; }
        else {
            int w = std::min((int)(HW * z), (int)(r.right - r.left)), h = (int)((HH - 46 + top) * w / HW);
            if (!s.hang) s.hang = new Hang, s.hang->through = true, s.hang->mon = m, s.hang->s = z, s.hang->create(false), fresh = true;
            s.hang->k = k, s.hang->top = top * z * HW / w;
            s.hang->place((r.left + r.right - w) / 2, r.top, w, h), s.hang->touch();
            if (fresh && try_until) s.hang->set_to(id("swing"), 9); // only for somebody who looks
            if (!s.hang->shown) s.hang->show(true);
        }
        lay(s);
    }
}
void season_try(int k) { trying = k, try_until = GetTickCount64() + 12000, season_sync(); }
void season_tick(bool locked) {
    static int day = 0;
    if (try_until && GetTickCount64() > try_until) try_until = 0, season_sync();
    if (int d = day_stamp(today()); d != day) day = d, season_sync(); // begins and ends by itself
    if (!locked) for (auto& s : spots) lay(s);
}
void season_end() { for (auto& s : spots) drop(s); spots.clear(); }
static const wchar_t* name_(int k) {
    static const wchar_t* n[][2] = {{L"", L""}, {L"Ramadan", L"رمضان"}, {L"Eid al-Fitr", L"عيد الفطر"}, {L"Eid al-Adha", L"عيد الأضحى"}, {L"Winter", L"الشتا"}, {L"Spring", L"الربيع"}};
    return T(n[k][0], n[k][1]);
}
void season_rows(Surface& u, Rows& s) {
    s.head(T(L"Seasons", L"المواسم"));
    s.sw(T(L"Small decorations for each season", L"زينة صغيرة لكل موسم"), T(L"They hang behind the windows, stand on the dock, and leave by themselves", L"بتتعلق ورا النوافذ، وبتوقف على الدوك، وبتروح لحالها"), "season.on", false);
    static const wchar_t* sub[][2] = {{L"", L""}, {L"Lanterns, a crescent and a warm colour", L"فوانيس وهلال ولون دافي"}, {L"Flags, balloons and sweets, three days", L"زينة وبالونات وحلو، ثلاث أيام"}, {L"Flags and a few sheep, four days", L"زينة وكم خروف، أربع أيام"}, {L"Snow on the edge of the dock, December to February", L"ثلج على حافة الدوك، من كانون الأول لشباط"}, {L"Blossoms and poppies, March to May", L"زهر ودحنون، من آذار لأيار"}};
    for (int k = 1; k < KINDS; ++k) {
        Rc r = s.row(name_(k), T(sub[k][0], sub[k][1]), 58, 190);
        u.button(id("strya", k), {r.r() - 176, r.cy() - 16, 96, 32}, 0, T(L"Preview", L"جرّبها"), [k] { season_try(k); });
        u.toggle(id("sontog", k), {r.r() - 62, r.cy() - 12, 44, 24}, cfg.b(keys[k], true), [k](bool v) { cfg.set(keys[k], v); });
    }
    if (!cfg.b("season.on", false)) return;
    s.sw(T(L"Hanging under the bar", L"معلّقة تحت البار"), L"", "season.hang", true);
    s.sw(T(L"On the dock", L"على الدوك"), T(L"They step aside when a window comes near", L"بتختفي لما تقرب نافذة منها"), "season.dock", true);
    s.sw(T(L"Warm colour in Ramadan", L"لون دافي برمضان"), T(L"While the accent follows the wallpaper", L"طول ما لون التمييز بيتبع الخلفية"), "season.colour", true);
    s.pick(T(L"Screens", L"الشاشات"), L"", "season.screen", L"all", {{L"all", T(L"All", L"الكل")}, {L"main", T(L"Main", L"الرئيسية")}});
}

bool selftest_season() {
    bool all[KINDS], none[KINDS]{}, ok = true;
    std::fill(all, all + KINDS, true);
    int n[KINDS]{}, runs[KINDS]{}, was = -1;
    SYSTEMTIME d{2026, 6, 0, 1, 12};
    for (int i = 0; i < 365 * 9 + 2; ++i, d = day_plus(d, 1)) { // nine years, over every edge
        Hijri h = hijri_of(d);
        int k = season_of(d, h, all);
        ++n[k];
        if (k != was) ++runs[k], was = k;
        ok &= (k == RAMADAN) == (h.m == 9) && (k == FITR) == (h.m == 10 && h.d < 4) && (k == ADHA) == (h.m == 12 && h.d > 9 && h.d < 14) && !season_of(d, h, none);
        if (k == WINTER) ok &= d.wMonth == 12 || d.wMonth < 3;
        if (k == SPRING) ok &= d.wMonth > 2 && d.wMonth < 6;
        bool two[KINDS]{}; // Ramadan switched off: the winter goes on
        two[WINTER] = true;
        ok &= (season_of(d, h, two) == WINTER) == (d.wMonth == 12 || d.wMonth < 3);
    }
    ok &= runs[RAMADAN] == 9 && n[RAMADAN] >= 9 * 29 && n[RAMADAN] <= 9 * 30 && n[FITR] == 27 && runs[FITR] == 9 && n[ADHA] >= 36 && n[ADHA] <= 40 && runs[WINTER] >= 9;
#ifdef BARQ_PROF
    if (!ok) wprintf(L"  seasons: ramadan %d days %d times, fitr %d, adha %d in %d, winter %d times\n", n[RAMADAN], runs[RAMADAN], n[FITR], n[ADHA], runs[ADHA], runs[WINTER]);
#endif
    ok &= season_of({2028, 2, 0, 29}, {1449, 8, 4}, all) == WINTER && season_of({2028, 3, 0, 1}, {1449, 8, 5}, all) == SPRING && season_of({2028, 6, 0, 1}, {1450, 1, 8}, all) == NONE && season_of({2028, 7, 0, 1}, {1450, 2, 8}, all, true) == WINTER;
    for (int k = 1; k < KINDS; ++k) { // each one paints something, and only inside its place
        auto a = pic_pixels((int)HW, 128, [&](Pic& p) { hanging(p, k, 46, 6); }), b = pic_pixels(700, 52, [&](Pic& p) { standing(p, k, 700, SH_); });
        auto count = [](auto& v) { return std::count_if(v.begin(), v.end(), [](uint32_t x) { return x >> 24 > 40; }); };
        long long edge = 0;
        for (int y = 0; y < 128; ++y) edge += (a[(size_t)y * (int)HW] >> 24) + (a[(size_t)y * (int)HW + (int)HW - 1] >> 24);
        for (int x = 0; x < (int)HW; ++x) edge += a[(size_t)127 * (int)HW + x] >> 24;
        for (int x = 0; x < 700; ++x) edge += b[x] >> 24;
        ok &= count(a) > 900 && count(b) > 500 && count(b) < 700 * 52 / 3 && edge == 0;
#ifdef BARQ_PROF
        if (edge) wprintf(L"  season %d: %lld at the edge\n", k, edge);
#endif
    }
    return ok;
}
