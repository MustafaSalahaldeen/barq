// The virtual desktops of Windows as dots in the bar. Which ones there are and which one is seen is read from the
// registry, where Explorer writes it down; going there is done with the keys that Windows has for it.
#include "watch.h"

namespace { struct Space { wstring id, name; }; }
static vector<Space> all;
static int cur = -1, aim = -1;             // which one is seen; where we are on the way to
static Watch watch;
static const wchar_t* PLACE = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops";

static vector<Space> spaces_from(const vector<BYTE>& ids, const vector<BYTE>& now, int& at) {
    vector<Space> v;
    at = -1;
    for (size_t i = 0; i + 16 <= ids.size() && v.size() < 64; i += 16) {
        GUID g;
        wchar_t t[40]{};
        memcpy(&g, ids.data() + i, 16), StringFromGUID2(g, t, 40);
        if (now.size() == 16 && !memcmp(now.data(), &g, 16)) at = (int)v.size();
        v.push_back({t, L""});
    }
    if (v.empty()) v.push_back({}); // nobody has made a second one yet
    if (at < 0 && v.size() == 1) at = 0;
    return v;
}
static wstring place() {
#ifdef BARQ_PROF
    if (wstring t = cfg.s("spaces.key"); !t.empty() || try_mode) return t; // for tests: a key of its own, never the desktops of the one who works here
#endif
    return PLACE;
}
static vector<BYTE> bytes(const wstring& key, const wchar_t* name) {
    vector<BYTE> b(1024);
    DWORD n = (DWORD)b.size();
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_BINARY, nullptr, b.data(), &n)) n = 0;
    return b.resize(n), b;
}
static void press(int what) { // -1 left, 1 right, 2 a new one, 3 close this one
#ifdef BARQ_PROF
    if (try_mode || !cfg.s("spaces.key").empty()) { wstring f = data_dir() + L"\\pressed.txt"; write_file(f, read_file(f) + std::to_string(what) + " "); return; }
#endif
    if (what == 2) send_keys({VK_LWIN, VK_CONTROL, 'D'});
    else if (what == 3) send_keys({VK_LWIN, VK_CONTROL, VK_F4});
    else send_keys({VK_LWIN, VK_CONTROL, (WORD)(what < 0 ? VK_LEFT : VK_RIGHT)});
}
static void hop() { // one at a time: the next one when Windows says that it has got there
    if (aim < 0 || aim == cur || cur < 0) { aim = -1; return; }
    press(aim < cur ? -1 : 1);
    SetTimer(host, 231, 1200, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), aim = -1; }); // it did not listen
}
static void look() {
    wstring k = place();
    auto now = bytes(k, L"CurrentVirtualDesktop");
    DWORD ses = 0;
    if (now.empty() && ProcessIdToSessionId(GetCurrentProcessId(), &ses) && k == PLACE) // older ones keep it here
        now = bytes(fmt(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\SessionInfo\\%u\\VirtualDesktops", ses), L"CurrentVirtualDesktop");
    int was = cur;
    all = spaces_from(bytes(k, L"VirtualDesktopIDs"), now, cur);
    for (auto& s : all) if (!s.id.empty()) s.name = trim(reg_str(HKEY_CURRENT_USER, (k + L"\\Desktops\\" + s.id).c_str(), L"Name"));
    if (aim >= (int)all.size()) aim = -1;
    if (cur != was && aim >= 0) hop();
    shell_update();
}
static wstring name_of(int i) { return !all[i].name.empty() ? all[i].name : fmt(T(L"Desktop %d", L"سطح المكتب %d"), i + 1); }
void spaces_sync() {
    bool on = false;
    for (int z = 0; z < 2; ++z) for (auto& k : cfg.list(z ? "bar.right" : "bar.left")) on |= k == L"spaces";
    on = on && cfg.b("bar.on", true) && !demo && !place().empty();
    if (on == (watch.n != 0)) return;
    if (on) { if (watch.on_key(HKEY_CURRENT_USER, place(), look)) look(); }
    else watch.stop(), all.clear(), cur = aim = -1;
}
void spaces_end() { watch.stop(); }
int spaces_count() { return (int)all.size(); }
int spaces_at() { return cur; }
wstring spaces_tip() { return cur >= 0 && cur < (int)all.size() ? name_of(cur) : wstring(T(L"Virtual desktops", L"أسطح المكتب")); }
void spaces_go(int i) {
    if (all.empty() || cur < 0) return;
    bool moves = aim >= 0;
    aim = std::clamp(i, 0, (int)all.size() - 1);
    if (!moves) hop();
}
void spaces_wheel(int d) {
    static ULONGLONG last = 0;
    if (GetTickCount64() - last < 160) return; // one desktop for one turn of the wheel
    last = GetTickCount64(), spaces_go((aim >= 0 ? aim : cur) - d);
}
void spaces_menu(POINT p) {
    vector<std::pair<int, wstring>> v;
    for (int i = 0; i < (int)all.size(); ++i) v.push_back({100 + i, name_of(i)});
    v.push_back({0, L""}), v.push_back({1, T(L"New desktop", L"سطح مكتب جديد")});
    if (all.size() > 1) v.push_back({2, T(L"Close this one (its windows move to the next)", L"سكّر هاد (ونوافذه بتروح للي جنبه)")});
    v.push_back({3, T(L"Show all of them", L"ورجيني إياهم كلهم")}), v.push_back({0, L""}), v.push_back({4, T(L"The bar...", L"البار...")});
    int c = popup(host, p, v, 100 + cur);
    if (c >= 100) spaces_go(c - 100);
    if (c == 1) press(2);
    if (c == 2) press(3);
    if (c == 3) send_keys({VK_LWIN, VK_TAB});
    if (c == 4) menu_shell(p, L"spaces", 0);
}
void spaces_paint(Surface& u, Rc r) { // a dot for each of them
    float w = r.w / std::max(1, (int)all.size()), x = u.to(id("spaceat"), (float)std::max(0, cur), 22, .8f);
    for (int i = 0; i < (int)all.size(); ++i) {
        uint64_t k = id("space", i);
        Rc c{r.x + i * w, r.y, w, r.h};
        float s = 6 + 2 * u.hov(k);
        u.fill({c.cx() - s / 2, c.cy() - s / 2, s, s}, s / 2, mix(th.dim, th.text, u.hov(k)));
        u.hit(k, c, [i](const Ev& e) { if (e.kind == WHEEL) spaces_wheel(e.wheel); else if (e.kind == RCLICK) spaces_menu(e.screen); else spaces_go(i); }, CLICK | RCLICK | WHEEL, name_of(i));
    }
    if (cur >= 0) u.fill({r.x + x * w + w / 2 - 7, r.cy() - 3.5f, 14, 7}, 3.5f, th.accent);
}
bool selftest_spaces() {
    vector<BYTE> a(48), none;
    for (int i = 0; i < 48; ++i) a[i] = (BYTE)(i / 16 + 1);
    int at = 5;
    auto v = spaces_from(a, vector<BYTE>(a.begin() + 16, a.begin() + 32), at);
    bool ok = v.size() == 3 && at == 1 && v[1].id == L"{02020202-0202-0202-0202-020202020202}";
    ok &= spaces_from(a, vector<BYTE>(16, 9), at).size() == 3 && at == -1; // it was closed a moment ago
    ok &= spaces_from(none, none, at).size() == 1 && at == 0;
    a.resize(40);
    return ok && spaces_from(a, none, at).size() == 2 && at == -1;
}
