// The one place that the rest of Barq talks to about sounds to focus by, removing programs, and who goes online for the first time.
#include "core.h"

void trio_tick(bool locked) {
    (void)locked, hum_tick();
    static int n = 0;
    if (++n % 20 == 0) hum_minute();
}
void trio_changed(const string& k) {
    if (k.empty() || k.rfind("hum.", 0) == 0) hum_changed(k);
}
void trio_end() { hum_end(); }
bool trio_go(const wstring& w) {
    if (w == L"sounds") hum_open();
    else if (w == L"programs") leave_open();
    else if (w == L"sounds:play") hum_play();
    else if (w == L"sounds:stop") hum_stop();
    else return false;
    return true;
}
#ifndef BARQ_PROF
bool trio_test(int, int) { return false; }
#else
bool trio_test(int n, int l) { // 380 to 399
    extern void test_hum(int), test_leave(int);
    if (n == 380) test_hum(l);
    else if (n == 381) test_leave(l);
    else return false;
    return true;
}
#endif
