// The one place that more.cpp talks to about the growing character, the good-morning screen, the seasons,
// the small games and the badges.
#include "core.h"

void joy_init() { morning_init(), season_sync(), badges_look(); }
void joy_tick(bool locked) {
    morning_tick(locked), season_tick(locked);
    if (!locked) grow_tick();
}
void joy_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("season.") || is("hijri.") || is("bar.") || is("dock.") || is("weather.l")) season_sync();
    if (is("pet.")) grow_changed(k);
    if (is("badge.")) badges_changed(k);
}
void joy_deed() { grow_look(true), badges_look(); } // something was really done
void joy_end() { season_end(), minis_end(); }
bool joy_go(const wstring& w) {
    if (w == L"grow") grow_open();
    else if (w == L"morning") morning_open(true);
    else if (w == L"badges") badges_open();
    else if (w == L"fun" || w.rfind(L"fun:", 0) == 0) minis_open(w.size() > 4 ? w.substr(4) : L"");
    else return false;
    return true;
}
#ifdef BARQ_PROF
void test_grow(int);
void test_minis(int);
bool joy_test(int n, int l) { // 320 to 339
    if (n == 320) test_grow(l);
    else if (n == 321) cfg.v.erase("morning.day"), morning_init();
    else if (n == 322) season_try(l);
    else if (n == 323) test_minis(l);
    else if (n == 324) deed(l == 1 ? L"tidy" : l == 2 ? L"lights" : fmt(L"theme:%d", l));
    else return false;
    return true;
}
#endif
