// The one place that the rest of Barq talks to about text inside screenshots, Start by the hour, cards of one's own, the whiteboard and voice commands.
#include "core.h"

void five_init() { speak_sync(); }
void five_tick(bool locked) { speak_tick(locked); }
void five_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("speak.")) speak_sync();
}
void five_key(int n) { if (n == 340) speak_start(true); }
void five_end() { speak_stop(true); }
bool five_go(const wstring& w) {
    if (w == L"listen") speak_start(false);
    else return false;
    return true;
}
#ifndef BARQ_PROF
bool five_test(int, int) { return false; }
#else
bool five_test(int n, int l) { // 340 and up
    extern void test_speak(int);
    if (n == 340) test_speak(l);
    else return false;
    return true;
}
#endif
