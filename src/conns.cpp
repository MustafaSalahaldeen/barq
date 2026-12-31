// Who uses the net: a page of the task manager. Without administrator rights the counters of the single
// connections stay shut, but Windows keeps a sum of bytes for each program (the one its own "data usage" page
// shows) and hands that out. Asked every two seconds, the difference is the speed. Only while the page is seen.
#include "core.h"
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <atomic>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.System.h>

namespace nc = winrt::Windows::Networking::Connectivity;
bool tasks_net(); // tasks.cpp

namespace {
struct Sum { double down = 0, up = 0; };
struct Talk { wstring key, who; double down = 0, up = 0, all = 0; vector<wstring> to; }; // to: with whom it is connected
struct Asked { bool ok = false; std::map<wstring, std::pair<wstring, Sum>> sums; std::map<wstring, std::pair<wstring, vector<wstring>>> to; ULONGLONG at = 0; };
}
static vector<Talk> talks;
static Asked before;
static std::map<wstring, Sum> first;
static long long from_ = 0;
static bool busy = false, sums_ok = true;
static wstring open_;

static wstring package_of(const wstring& path) { // ...\WindowsApps\Name_1.2_x64__hash\x.exe -> Name_hash
    size_t a = lower(path).find(L"\\windowsapps\\");
    if (a == wstring::npos) return L"";
    wstring d = path.substr(a + 13);
    d = d.substr(0, d.find(L'\\'));
    size_t b = d.find(L'_'), e = d.find_last_of(L'_');
    return b == wstring::npos || b == e ? L"" : d.substr(0, b) + d.substr(e);
}
static wstring drive_of(const wstring& nt, const vector<std::pair<wstring, wstring>>& drives) {
    for (auto& [dev, letter] : drives) if (nt.size() > dev.size() && nt[dev.size()] == L'\\' && !_wcsnicmp(nt.c_str(), dev.c_str(), dev.size())) return letter + nt.substr(dev.size());
    return nt;
}
static vector<std::pair<wstring, wstring>> drives_now() {
    vector<std::pair<wstring, wstring>> v;
    for (wchar_t c = L'A'; c <= L'Z'; ++c) { wchar_t d[3] = {c, L':'}, t[256]{}; if (QueryDosDeviceW(d, t, 256)) v.push_back({t, d}); }
    return v;
}
static std::pair<wstring, wstring> key_of(const wstring& path) { // the same program under one name, however it is told
    wstring p = package_of(path);
    if (!p.empty()) return {lower(p), p};
    return {path.find(L':') != wstring::npos ? app_key(path) : lower(path), path};
}
static wstring address(const BYTE* a, bool six, DWORD port) {
    wstring o;
    if (!six) o = fmt(L"%d.%d.%d.%d", a[0], a[1], a[2], a[3]);
    else {
        static auto f = (PWSTR(NTAPI*)(const void*, PWSTR))GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlIpv6AddressToStringW");
        wchar_t b[64]{};
        if (f) f(a, b);
        o = L"[" + wstring(b) + L"]";
    }
    return o + fmt(L":%d", (int)(((port & 255) << 8) | ((port >> 8) & 255)));
}
static wstring path_of(DWORD pid) {
    wchar_t b[MAX_PATH * 2]{};
    DWORD n = _countof(b);
    HANDLE h = pid > 4 ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    if (!h) return L"";
    if (!QueryFullProcessImageNameW(h, 0, b, &n)) n = 0;
    CloseHandle(h);
    return wstring(b, n);
}
template <class Tab, class F> static void table(int family, F each) {
    ULONG n = 0;
    vector<BYTE> b;
    for (int i = 0; i < 4; ++i) {
        ULONG r = GetExtendedTcpTable(b.empty() ? nullptr : b.data(), &n, FALSE, family, TCP_TABLE_OWNER_PID_CONNECTIONS, 0);
        if (r == NO_ERROR && !b.empty()) { auto* t = (Tab*)b.data(); for (DWORD k = 0; k < t->dwNumEntries; ++k) each(t->table[k]); return; }
        if (r != ERROR_INSUFFICIENT_BUFFER) return;
        b.assign(n += 2048, 0);
    }
}
static Asked ask(long long from) { // on a thread of its own
    Asked o;
    auto drives = drives_now();
    std::map<DWORD, wstring> paths;
    auto add = [&](DWORD pid, const wstring& to) {
        auto i = paths.find(pid);
        if (i == paths.end()) i = paths.emplace(pid, path_of(pid)).first;
        auto [k, who] = key_of(i->second);
        auto& e = o.to[k];
        e.first = who, e.second.push_back(to);
    };
    table<MIB_TCPTABLE_OWNER_PID>(AF_INET, [&](MIB_TCPROW_OWNER_PID& r) { if (r.dwState == MIB_TCP_STATE_ESTAB && (r.dwRemoteAddr & 255) != 127) add(r.dwOwningPid, address((BYTE*)&r.dwRemoteAddr, false, r.dwRemotePort)); });
    static const BYTE self6[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    table<MIB_TCP6TABLE_OWNER_PID>(AF_INET6, [&](MIB_TCP6ROW_OWNER_PID& r) { if (r.dwState == MIB_TCP_STATE_ESTAB && memcmp(r.ucRemoteAddr, self6, 16)) add(r.dwOwningPid, address(r.ucRemoteAddr, true, r.dwRemotePort)); });
    try {
        if (auto p = nc::NetworkInformation::GetInternetConnectionProfile()) {
            nc::NetworkUsageStates st{nc::TriStates::DoNotCare, nc::TriStates::DoNotCare};
            auto a = winrt::clock::from_time_t(from), b = winrt::clock::now() + std::chrono::minutes(1);
            auto op = p.GetAttributedNetworkUsageAsync(a, b, st);
            if (op.wait_for(std::chrono::seconds(4)) == winrt::Windows::Foundation::AsyncStatus::Completed) {
                for (auto u : op.GetResults()) {
                    auto [k, who] = key_of(drive_of(wstring(u.AttributionId()), drives));
                    auto& e = o.sums[k];
                    e.first = who, e.second.down += (double)u.BytesReceived(), e.second.up += (double)u.BytesSent();
                }
                o.ok = true;
            } else op.Cancel();
        }
    } catch (...) {}
    o.at = GetTickCount64();
    return o;
}
static vector<Talk> compare(const Asked& a, const Asked& b, std::map<wstring, Sum>& start) { // a: the time before
    vector<Talk> v;
    double sec = a.at ? std::max(.5, (b.at - a.at) / 1000.) : 0;
    auto of = [&](const wstring& k, const wstring& who) -> Talk& { for (auto& t : v) if (t.key == k) return t; v.push_back({k, who}); return v.back(); };
    for (auto& [k, e] : b.sums) {
        auto i = a.sums.find(k);
        auto s = start.emplace(k, !a.ok ? e.second : Sum{}).first->second; // one that comes later began with nothing
        double d = i == a.sums.end() ? (a.ok ? e.second.down : 0) : e.second.down - i->second.second.down, u = i == a.sums.end() ? (a.ok ? e.second.up : 0) : e.second.up - i->second.second.up;
        double all = std::max(0., e.second.down + e.second.up - s.down - s.up);
        if (all < 1 && !b.to.count(k)) continue; // quiet since the page was opened
        auto& t = of(k, e.first);
        t.all = all;
        if (sec > 0 && a.ok) t.down = std::max(0., d) / sec, t.up = std::max(0., u) / sec;
    }
    for (auto& [k, e] : b.to) of(k, e.first).to = e.second;
    std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { double p = x.down + x.up, q = y.down + y.up; return p != q ? p > q : x.all != y.all ? x.all > y.all : x.to.size() > y.to.size(); });
    return v;
}
void conns_tick() {
    if (!tasks_net()) { if (from_ && !busy) talks.clear(), before = {}, first.clear(), from_ = 0, open_.clear(); return; }
#ifdef BARQ_PROF
    if (cfg.b("net.fake", false)) { // for tests: not the programs of the one who works here
        from_ = 1, talks = {{L"a", L"C:\\Program Files\\Game\\Launcher.exe", 8.4e6, 1.1e5, 9.3e7, {L"203.0.113.9:443", L"203.0.113.10:443"}}, {L"b", L"Shop.Music_8wekyb", 2.1e5, 9e3, 4e6, {L"[2001:db8::7]:443"}}, {L"c", L"", 0, 0, 0, {L"192.168.1.20:445"}}, {L"d", L"C:\\Windows\\System32\\svchost.exe", 0, 512, 80000, {}}};
        return;
    }
#endif
    if (busy) return;
    if (!from_) from_ = (long long)time(nullptr) - 60;
    busy = true;
    bg([f = from_] {
        auto n = ask(f);
        ui([n, f] {
            busy = false;
            if (f != from_ || !tasks_net()) { conns_tick(); return; }
            sums_ok = n.ok;
            if (n.ok || !before.ok) talks = compare(before, n, first), before = n;
            touch_all();
        });
    });
}
void conns_paint(Surface& u, Rc r, float& scroll, float& most, const wstring& find) {
    const float C[] = {104, 104, 104, 96};
    const wchar_t* hn[] = {T(L"Down", L"تنزيل"), T(L"Up", L"رفع"), T(L"Since opened", L"من لما فتحت"), T(L"Connections", L"اتصالات")};
    float hx = r.r() - 14;
    for (int i = 4; i-- > 0;) hx -= C[i], u.text(hn[i], {hx, r.y - 36, C[i] - 6, 30}, 12, th.dim, RIGHT, 600);
    u.text(sums_ok ? T(L"Windows counts the bytes of each program, on the connection to the internet. Click one to see with whom it is connected.", L"الويندوز بيعدّ البايتات لكل برنامج، عالاتصال اللي للنت. اكبس على واحد لتشوف مع مين متصل.")
                   : T(L"Windows does not tell the speed of each program now, so only the open connections are shown; the total is below.", L"الويندوز مش عم يعطي سرعة كل برنامج هسا، فبنعرض بس الاتصالات المفتوحة، والمجموع تحت."),
        {r.x + 4, r.b() - 22, r.w - 8, 20}, 12, sums_ok ? th.dim : rgb(0xf5a524));
    r.h -= 28;
    size_t from = u.hits.size();
    u.clip(r);
    float y = r.y - u.to(id("cscroll"), scroll, 24), all = 0;
    for (auto& t : talks) {
        wstring n = t.who.empty() ? wstring(T(L"System", L"النظام")) : who_name(t.who);
        if (!find.empty() && lower(n).find(find) == wstring::npos && t.key.find(find) == wstring::npos) continue;
        bool op = open_ == t.key + L"*";
        float h = 44 + (op ? std::max<size_t>(1, std::min<size_t>(t.to.size(), 12)) * 20 + 10.f : 0);
        Rc a{r.x, y, r.w, h - 4};
        y += h, all += h;
        if (a.b() < r.y || a.y > r.b()) continue;
        uint64_t k = idw("conn", t.key);
        u.fill(a, 11 * th.radius, op ? th.fill : mix(fade(th.fill, 0), th.fill2, u.hov(k)));
        if (auto* p = t.who.empty() ? nullptr : icon(who_icon(t.who))) u.img(p, {a.x + 10, a.y + 8, 24, 24});
        else u.fill({a.x + 10, a.y + 8, 24, 24}, 7, th.fill2);
        u.text(n, {a.x + 44, a.y, a.w - 44 - 424, 40}, 13.5f, th.text, LEFT, 600);
        auto speed = [](double v) { return v < 100 ? wstring(L"-") : size_text(v) + T(L"/s", L"/ث"); };
        wstring v[] = {sums_ok ? speed(t.down) : L"", sums_ok ? speed(t.up) : L"", sums_ok ? t.all < 1 ? wstring(L"-") : size_text(t.all) : L"", t.to.empty() ? wstring(L"-") : fmt(L"%d", (int)t.to.size())};
        float cx = r.r() - 14;
        for (int i = 4; i-- > 0;) cx -= C[i], u.text(v[i], {cx, a.y, C[i] - 6, 40}, 13, i < 2 && v[i] != L"-" ? th.text : th.dim, RIGHT, i < 2 && v[i] != L"-" ? 650 : 500);
        if (op) {
            if (t.to.empty()) u.text(T(L"No open connection right now", L"ما في اتصال مفتوح هسا"), {a.x + 44, a.y + 38, a.w - 60, 20}, 12, th.dim);
            for (size_t i = 0; i < t.to.size() && i < 12; ++i) u.text(L"\u200E" + t.to[i] + (i == 11 && t.to.size() > 12 ? fmt(L"  + %d", (int)t.to.size() - 12) : L""), {a.x + 44, a.y + 38 + i * 20, a.w - 60, 20}, 12, th.dim);
        }
        u.hit(k, a, [q = t.key + L"*"](const Ev&) { open_ = open_ == q ? L"" : q; });
    }
    u.unclip(), u.trim_hits(from, r);
    if (talks.empty()) u.text(from_ && before.at ? T(L"Nobody is connected", L"ما حدا متصل") : T(L"One moment...", L"لحظة..."), {r.x, r.y + 60, r.w, 30}, 14, th.dim, CENTER);
    most = std::max(0.f, all - r.h), scroll = std::min(scroll, most);
    if (most > 0) { float hh = std::max(24.f, r.h * r.h / (r.h + most)); u.fill({r.r() + 6, r.y + (r.h - hh) * std::min(1.f, scroll / most), 4, hh}, 2, th.fill2); }
}
#ifdef BARQ_PROF
void test_conns() { // what comes back on this PC, without names
    bg([] {
        long long f = (long long)time(nullptr) - 60;
        auto a = ask(f);
        Sleep(3000);
        auto b = ask(f);
        std::map<wstring, Sum> s;
        auto v = compare(a, b, s);
        double d = 0;
        int c = 0, paths = 0;
        for (auto& t : v) d += t.down + t.up, c += (int)t.to.size(), paths += t.who.find(L':') != wstring::npos;
        write_file(data_dir() + L"\\conns.txt", utf8(fmt(L"sums %d: %d programs, %.0f bytes a second; %d connections; %d rows, %d of them files", b.ok, (int)b.sums.size(), d, c, (int)v.size(), paths)));
    });
}
#endif

bool selftest_conns() {
    bool ok = package_of(L"C:\\Program Files\\WindowsApps\\Shop.Music_1.2.0_x64__8wekyb\\a.exe") == L"Shop.Music_8wekyb" && package_of(L"C:\\x\\a.exe").empty() && package_of(L"C:\\Program Files\\WindowsApps\\odd\\a.exe").empty();
    vector<std::pair<wstring, wstring>> d = {{L"\\Device\\HarddiskVolume3", L"C:"}, {L"\\Device\\HarddiskVolume30", L"D:"}};
    ok &= drive_of(L"\\device\\harddiskvolume3\\a\\b.exe", d) == L"C:\\a\\b.exe" && drive_of(L"\\Device\\HarddiskVolume30\\b.exe", d) == L"D:\\b.exe" && drive_of(L"Shop_x", d) == L"Shop_x";
    BYTE ip[] = {10, 0, 0, 7};
    ok &= address(ip, false, 0xBB01) == L"10.0.0.7:443";
    Asked a, b;
    a.ok = b.ok = true, a.at = 1000, b.at = 3000;
    a.sums[L"x"] = {L"X", {1000, 100}}, b.sums[L"x"] = {L"X", {5000, 300}}, b.sums[L"new"] = {L"New", {200, 0}}, a.sums[L"still"] = b.sums[L"still"] = {L"Still", {7, 7}}, b.to[L"y"] = {L"Y", {L"1", L"2"}};
    std::map<wstring, Sum> s;
    compare({}, a, s);
    auto v = compare(a, b, s);
    ok &= v.size() == 3 && v[0].key == L"x" && v[0].down == 2000 && v[0].up == 100 && v[0].all == 4200 && v[1].key == L"new" && v[1].down == 100 && v[2].to.size() == 2;
    return ok;
}
