// The one place that the rest of Barq talks to about large clocks, occasions, timers, cities, voice notes and the week.
#include "core.h"

void also_init() { timers_init(); }
void also_tick(bool locked) {
    if (demo || locked) return;
    timers_tick(), occ_tick();
}
void also_end() { timers_end(); }
bool also_go(const wstring& w) {
    if (w == L"clock") clock_open(0);
    else return false;
    return true;
}
bool also_size(const wstring& k, SIZE& z) { return clock_size(k, z) || occ_size(k, z) || cities_size(k, z); }
bool also_card(Surface& u, const wstring& k, Rc r) { return clock_card(u, k, r) || occ_card(u, k, r) || cities_card(u, k, r); }
bool also_click(const wstring& k) { return occ_click(k) || (k == L"cities" && (clock_open(2), true)); }
bool also_glass(const wstring& k) { return clock_own_glass(k); }
bool also_second(const wstring& k) { return clock_second(k); }

// the home panel
static bool two() { return cfg.b("clock.home", true); }
int also_home_h() { return timers_home_h() + (two() ? 46 : 0); }
void also_home(Surface& u, float x, float y, float w) {
    timers_home(u, x, y, w), y += timers_home_h();
    if (two()) u.button(id("hclock"), {x, y, w, 36}, 0xE916, T(L"Timers, stopwatch, cities", L"مؤقتات، ساعة توقيف، مدن"), [] { panels_close(), clock_open(0); });
}
void also_day_rows(Surface& u, Rows& s) {
    s.head(T(L"Timers, stopwatch, cities", L"مؤقتات وساعة توقيف ومدن"));
    s.sw(T(L"A button in the home panel", L"كبسة بلوحة اليوم"), T(L"Also in Start: barq:clock. All of them go on after a restart", L"وكمان بقائمة ابدأ: الساعة. وكلهم بكمّلوا بعد إعادة التشغيل"), "clock.home", true);
    u.button(id("clockopen"), {s.x, s.y, 220, 38}, 0xE916, T(L"Open the clock", L"افتح الساعة"), [] { clock_open(0); }), s.y += 46;
}
void also_card_rows(Surface& u, Rows& s) { clock_rows(u, s); }

#ifndef BARQ_PROF
bool also_test(int, int) { return false; }
#else
bool also_test(int n, int l) {
    extern void test_timers(int);
    if (n == 0) test_timers(l);
    else return false;
    return true;
}
#endif
