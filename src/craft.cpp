// The one place that more.cpp talks to about the workshop for wallpapers, characters that dance, and groups of windows.
#include "core.h"

void craft_init() { groups_sync(); }
void craft_tick(bool locked) { dance_tick(locked), groups_tick(locked); }
void craft_changed(const string& k) {
    if (k.empty() || k.rfind("groups.", 0) == 0 || k.rfind("zones.key", 0) == 0) groups_sync();
}
void craft_windows() { groups_windows(); }
void craft_key(int n) { groups_key(n); }
void craft_end() { workshop_end(), groups_end(); }
bool craft_go(const wstring& w) {
    if (w == L"workshop") workshop_open(0);
    else if (w == L"groups") groups_open();
    else return false;
    return true;
}
#ifndef BARQ_PROF
bool craft_test(int, int) { return false; }
#else
bool craft_test(int n, int l) { // 400 to 419
    extern void test_workshop(int), test_dance(int), test_groups(int, int);
    if (n == 400) test_workshop(l);
    else if (n == 401) test_dance(l);
    else if (n >= 402 && n < 420) test_groups(n, l);
    else return false;
    return true;
}
#endif
