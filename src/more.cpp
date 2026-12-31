// The one place that main.cpp talks to about themes, locks, who listens, ping, games, headphones and plain text.
#include "core.h"

static constexpr float M = 18;
Rc WinFrame::frame_() {
    Rc r = Rc{0, 0, W(), H()}.in(M);
    shadow(r, 26 * th.radius, M, .10f), glass(r, 26 * th.radius, .45f);
    hit(id("back"), r, [this](const Ev&) { focus = nullptr; });
    hit(id("drag"), {r.x, r.y, r.w, 62}, [this](const Ev&) { drag(); }, DOWN);
    Rc lg{r.x + 22, r.y + 18, 34, 34};
    fill(lg, 11 * th.radius, th.accent), glyph(sign, lg, 17, th.on_accent);
    text(name, {r.x + 68, r.y + 17, r.w - 140, 34}, 20, th.text, LEFT, 700);
    iconbtn(id("x"), {r.r() - 50, r.y + 18, 34, 34}, 0xE711, [this] { hide(true); }, L"", 12);
    return {r.x + 24, r.y + 70, r.w - 48, r.h - 70 - 20};
}
void WinFrame::bar_(Rc list, float at) {
    if (most <= 0) return;
    float hh = std::max(24.f, list.h * list.h / (list.h + most));
    fill({W() - M - 12, list.y + (list.h - hh) * std::min(1.f, at / most), 4, hh}, 2, th.fill2);
}

static const App* of_package(const wstring& who) {
    wstring k = lower(who) + L"!";
    for (auto& a : all_apps) if (a.key.rfind(k, 0) == 0) return &a;
    return nullptr;
}
wstring who_name(const wstring& who) {
    if (who.find(L':') != wstring::npos) return app_name(Win{nullptr, L"", app_key(who), who, nullptr, false, false});
    if (auto* a = of_package(who)) return a->name;
    wstring n = who.substr(0, who.find(L'_')); // "Microsoft.WindowsCamera_8wek..."
    size_t dot = n.find_last_of(L'.');
    return dot == wstring::npos || dot + 1 == n.size() ? n : n.substr(dot + 1);
}
wstring who_icon(const wstring& who) {
    if (who.find(L':') != wstring::npos) return who;
    auto* a = of_package(who);
    return a ? a->target : L"";
}

void more_init() {
    if (demo) return;
    lock_init(), uses_sync(), plain_sync();
    across_sync(false), spaces_sync(), newcomers_sync();
}
void more_tick(bool locked) {
    if (demo) return;
    lock_tick(locked), across_tick(locked), ping_tick(); // also while the PC is locked: they stop by themselves then
    if (locked) return;
    uses_tick(), help_tick(), newcomers_tick(locked), heavy_tick(locked);
}
void more_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("lock.")) lock_windows();
    if (is("uses.")) uses_sync();
    if (is("plain.")) plain_sync();
    if (is("mouse.")) across_changed();
    if (is("startup.")) newcomers_sync();
    if (is("bar.")) spaces_sync();
    if (is("ping.") || is("bar.") || is("overlay.")) ping_tick();
}
void more_windows() { lock_windows(); }
void more_screens() { SetTimer(host, 230, 900, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), across_screens(); }); }
void more_key(int n) { if (n == 220) plain_key(); }
void more_end() { across_end(), spaces_end(), newcomers_end(), lock_end(), ping_end(), help_end(), plain_end(); }
bool more_go(const wstring& w) {
    if (w == L"games") games_open();
    else if (w == L"ping") ping_open();
    else if (w == L"uses") uses_open();
    else if (w == L"arrange") arrange_open();
    else if (w == L"helper") help_open();
    else if (w == L"lock") lock_all();
    else if (w == L"screens") across_open();
    else if (w == L"check" || w.rfind(L"check:", 0) == 0) check_open(w.substr(std::min<size_t>(6, w.size())));
    else return game_go(w);
    return true;
}
#ifndef BARQ_PROF
bool more_test(WPARAM, LPARAM) { return false; }
#else
bool more_test(WPARAM w, LPARAM l) { // 220 and up
    extern void test_outs(int), test_plain(int), test_help(int), test_uses(int), test_lock(int), test_themes(int), test_conns(), test_games();
    extern void test_across(int), test_heavy();
    if (w == 220) test_outs((int)l);
    else if (w == 221) test_plain((int)l);
    else if (w == 222) test_help((int)l);
    else if (w == 223) test_uses((int)l);
    else if (w == 224) test_lock((int)l);
    else if (w == 225) test_themes((int)l);
    else if (w == 226) test_conns();
    else if (w == 227) test_games();
    else if (w == 240) test_across((int)l);
    else if (w == 241) test_heavy();
    else return false;
    return true;
}
#endif
