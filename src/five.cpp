// The one place that the rest of Barq talks to about text inside screenshots, Start by the hour, cards of one's own, the whiteboard and voice commands.
#include "core.h"

void five_init() { speak_sync(), seek_sync(); }
void five_tick(bool locked) { speak_tick(locked), seek_tick(locked), often_tick(locked); }
void five_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("speak.")) speak_sync();
    if (is("seek.") || is("shot.dir")) seek_sync();
}
void five_key(int n) { if (n == 340) speak_start(true); }
void five_end() { speak_stop(true), seek_end(), often_end(), mine_end(), board_end(); }
bool five_go(const wstring& w) {
    if (w == L"listen") speak_start(false);
    else if (w == L"board") board_open();
    else if (w == L"mycards") mine_open(0);
    else if (w == L"find") seek_window();
    else if (w.rfind(L"picture:", 0) == 0) seek_open(w.substr(8));
    else return false;
    return true;
}
#ifndef BARQ_PROF
bool five_test(int, int) { return false; }
#else
bool five_test(int n, int l) { // 340 and up
    extern void test_speak(int), test_seek(int), test_often(int), test_mine(int), test_board(int);
    if (n == 340) test_speak(l);
    else if (n == 341) test_seek(l);
    else if (n == 342) test_often(l);
    else if (n == 343) test_mine(l);
    else if (n == 344) test_board(l);
    else return false;
    return true;
}
#endif
