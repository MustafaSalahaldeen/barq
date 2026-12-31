// The one place that the rest of Barq talks to about the phone remote, files to another PC, rules and the time machine for windows.
#include "lan.h"

static void watch() { // only as long as somebody wants to know about the network
    bool net = false;
    for (auto& r : split(cfg.s("rules.list"), L'|')) net |= r.rfind(L"1>net>", 0) == 0;
    lan_watch(!demo && (cfg.b("remote.on", false) || cfg.b("send.on", false) || (net && cfg.b("rules.on", true))));
}
void near_init() { near_changed(""); }
void near_changed(const string& k) {
    if (demo) return;
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("remote.")) remote_changed(k);
    if (is("send.")) send_changed(k);
    if (is("rules.")) rules_changed(k);
    if (is("past.")) past_changed(k);
    if (is("remote.on") || is("send.on") || is("rules.")) watch();
}
void near_tick(bool locked) { remote_tick(locked), send_tick(locked), rules_tick(locked), past_tick(locked); }
void near_net() { remote_net(), send_net(), rules_net(); }
void near_end() { lan_watch(false), remote_end(), send_end(); }
bool near_go(const wstring& w) {
    if (w == L"remote") remote_open();
    else if (w == L"send") send_open();
    else if (w == L"rules") rules_open();
    else if (w == L"past") past_open();
    else return false;
    return true;
}
float near_mark(Surface* s, float right, float cy, float a) {
    float w = remote_mark(s, right, cy, a);
    return w + send_mark(s, right - w, cy, a);
}
#ifndef BARQ_PROF
void near_test(int, LPARAM) {}
#else
void near_test(int n, LPARAM l) {
    extern void test_remote(int), test_send(int), test_rules(int), test_past(int);
    if (n == 0) test_remote((int)l);
    else if (n == 1) test_send((int)l);
    else if (n == 2) test_rules((int)l);
    else if (n == 3) test_past((int)l);
}
#endif
