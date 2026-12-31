// The one place that the rest of Barq talks to about large clocks, occasions, timers, cities, voice notes and the week.
#include "core.h"

void also_init() {}
void also_tick(bool locked) {
    if (demo || locked) return;
    occ_tick();
}
void also_end() {}
bool also_go(const wstring&) { return false; }
bool also_test(int, int) { return false; }
bool also_size(const wstring& k, SIZE& z) { return clock_size(k, z) || occ_size(k, z); }
bool also_card(Surface& u, const wstring& k, Rc r) { return clock_card(u, k, r) || occ_card(u, k, r); }
bool also_click(const wstring& k) { return occ_click(k); }
bool also_glass(const wstring& k) { return clock_own_glass(k); }
bool also_second(const wstring& k) { return clock_second(k); }
int also_home_h(int) { return 0; }
void also_home(Surface&, float, float, float) {}
void also_day_rows(Surface&, Rows&) {}
void also_card_rows(Surface& u, Rows& s) { clock_rows(u, s); }
