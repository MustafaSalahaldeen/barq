// The one place that more.cpp talks to about what came with 0.10: care for OLED screens, letters in the wrong language,
// strokes with the mouse, the glow around the screen, the board on a screen of its own, currencies, files that are there twice.
#include "core.h"

void ten_init() { if (!demo) twist_sync(), strokes_sync(true), side_sync(); }
void ten_tick(bool locked) { oled_tick(locked), strokes_tick(locked), side_tick(locked), money_tick(locked); }
void ten_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("oled.")) oled_changed();
    if (is("twist.")) twist_sync();
    if (is("strokes.")) strokes_sync(false);
    if (is("side.") || is("look.") || is("general.")) side_sync();
    if (is("money.")) money_changed();
}
void ten_windows() { side_windows(); }
void ten_key(int n) { if (n == 420) twist_key(); }
void ten_end() { twist_end(), strokes_end(), halo_end(), side_end(), twins_end(); }
bool ten_go(const wstring& w) {
    if (w == L"twins") twins_open();
    else if (w == L"money") settings_open(L"panels");
    else if (w == L"twist") twist_key();
    else if (w == L"side") side_flip();
    else return strokes_go(w);
    return true;
}
#ifndef BARQ_PROF
bool ten_test(int, int) { return false; }
#else
bool ten_test(int n, int l) { // 420 to 439
    extern void test_stop(int), test_twist(int), test_strokes(int), test_halo(int), test_side(int), test_twins(int);
    if (n == 420) test_stop(l);
    else if (n == 421) test_twist(l);
    else if (n == 422) test_strokes(l);
    else if (n == 423) test_halo(l);
    else if (n == 424) test_side(l);
    else if (n == 425) test_twins(l);
    else if (n == 426) write_file(data_dir() + L"\\oled.txt", utf8(fmt(L"faint %.2f shift %.0f,%.0f", oled_faint(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY)), oled_shift(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY)).x, oled_shift(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY)).y)));
    else return false;
    return true;
}
#endif
