// The one place that more.cpp talks to about the growing character, the good-morning screen, the seasons,
// the small games and the badges.
#include "core.h"

void joy_init() { morning_init(), season_sync(); }
void joy_tick(bool locked) {
    morning_tick(locked), season_tick(locked);
    if (!locked) grow_tick();
}
void joy_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("season.") || is("hijri.") || is("bar.") || is("dock.") || is("weather.l")) season_sync();
    if (k.empty() || k.rfind("pet.", 0) == 0) grow_changed(k);
}
void joy_deed() { grow_look(true); } // something was really done
void joy_end() { season_end(); }
bool joy_go(const wstring& w) {
    if (w == L"grow") grow_open();
    else if (w == L"morning") morning_open(true);
    else return false;
    return true;
}
#ifdef BARQ_PROF
void test_grow(int);
bool joy_test(int n, int l) { // 320 to 339
    if (n == 320) test_grow(l);
    else if (n == 321) cfg.v.erase("morning.day"), morning_init();
    else if (n == 322) season_try(l);
    else return false;
    return true;
}
#endif
