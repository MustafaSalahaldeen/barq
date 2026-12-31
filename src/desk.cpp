// The one place that more.cpp talks to about pictures that float above everything, reading QR codes, the backup of the settings and game sessions.
#include "core.h"

void desk_init() { floats_init(); }
void desk_tick(bool locked) {
    if (locked) return;
    plays_tick(), floats_tick(), arc_tick();
}
void desk_changed(const string& k) { if (k.empty() || k.rfind("float.", 0) == 0) floats_changed(); }
void desk_end() { floats_end(); }
bool desk_go(const wstring& w) {
    if (w == L"sessions") plays_open();
    else if (w == L"readqr") readqr_soon(false);
    else if (w == L"readqr:all") readqr_soon(true);
    else if (w == L"float") floats_menu();
    else if (w == L"backup") arc_open();
    else return false;
    return true;
}
#ifndef BARQ_PROF
bool desk_test(int, int) { return false; }
#else
bool desk_test(int n, int l) { // 360 to 379
    extern void test_plays(int), test_floats(int), test_readqr(int), test_arc(int);
    if (n == 360) test_plays(l);
    else if (n == 361) test_floats(l);
    else if (n == 362) test_readqr(l);
    else if (n == 363) test_arc(l);
    else return false;
    return true;
}
#endif
