// The one place that the rest of Barq talks to about large clocks, occasions, timers, cities, voice notes and the week.
#include "core.h"

void also_init() { timers_init(); }
void also_tick(bool locked) {
    if (!demo) voice_tick(locked); // it ends when the PC is locked
    if (demo || locked) return;
    timers_tick(), occ_tick(), week_tick();
}
void also_changed(const string& k) { if (k.rfind("usage.", 0) == 0 || k.rfind("week.", 0) == 0 || k == "game.log") week_changed(); }
bool good_moment() {
    if (play.on || hushed() || note_busy()) return false;
#ifdef BARQ_PROF
    return true; // nobody touches the mouse of a test
#else
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    return GetTickCount() - li.dwTime < 60000 && !full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY));
#endif
}
void also_end() { voice_end(), timers_end(), week_end(); }
bool also_go(const wstring& w) {
    if (w == L"clock") clock_open(0);
    else if (w == L"voice") voice_open();
    else if (w == L"week") week_open();
    else return false;
    return true;
}
bool also_size(const wstring& k, SIZE& z) { return clock_size(k, z) || occ_size(k, z) || cities_size(k, z) || mine_size(k, z); }
bool also_card(Surface& u, const wstring& k, Rc r) { return clock_card(u, k, r) || occ_card(u, k, r) || cities_card(u, k, r) || mine_card(u, k, r); }
bool also_click(const wstring& k) { return occ_click(k) || (k == L"cities" && (clock_open(2), true)) || mine_click(k); }
bool also_glass(const wstring& k) { return clock_own_glass(k) || mine_glass(k); }
bool also_second(const wstring& k) { return clock_second(k) || mine_second(k); }

// the home panel
static bool b_clock() { return cfg.b("clock.home", true); }
static bool b_voice() { return cfg.b("voice.home", true); }
int also_home_h() { return timers_home_h() + (b_clock() || b_voice() ? 46 : 0); }
void also_home(Surface& u, float x, float y, float w) {
    timers_home(u, x, y, w), y += timers_home_h();
    bool c = b_clock(), v = b_voice();
    float bw = c && v ? (w - 8) / 2 : w;
    if (v) u.button(id("hvoice"), {x, y, bw, 36}, voice_on() ? 0xE71A : 0xE720, voice_on() ? T(L"Stop recording", L"وقّف التسجيل") : T(L"Record a voice note", L"سجّل ملاحظة صوتية"), [] { voice_start(); }), x += bw + 8;
    if (c) u.button(id("hclock"), {x, y, bw, 36}, 0xE916, T(L"Clock and timers", L"الساعة والمؤقتات"), [] { panels_close(), clock_open(0); });
}
void also_day_rows(Surface& u, Rows& s) {
    s.head(T(L"Timers, stopwatch, cities", L"مؤقتات وساعة توقيف ومدن"));
    s.sw(T(L"A button in the home panel", L"كبسة بلوحة اليوم"), T(L"Also in Start: barq:clock. All of them go on after a restart", L"وكمان بقائمة ابدأ: الساعة. وكلهم بكمّلوا بعد إعادة التشغيل"), "clock.home", true);
    u.button(id("clockopen"), {s.x, s.y, 220, 38}, 0xE916, T(L"Open the clock", L"افتح الساعة"), [] { clock_open(0); }), s.y += 46;
    voice_rows(u, s), week_rows(u, s);
}
void also_card_rows(Surface& u, Rows& s) { clock_rows(u, s); }

#ifndef BARQ_PROF
bool also_test(int, int) { return false; }
#else
bool also_test(int n, int l) {
    extern void test_timers(int), test_voice(int), test_week(int);
    if (n == 0) test_timers(l);
    else if (n == 1) test_voice(l);
    else if (n == 2) test_week(l);
    else return false;
    return true;
}
#endif
