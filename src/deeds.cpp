// What was really done, once and for all: the growing character and the badges both read it from here.
// deeds.txt: "2026-12-31|focus|2", "2026-12-31|theme:Petra|1". It is only written while one of the two is switched
// on. What the daily portion brings is kept like the rest, but nowhere shown as a number and never a badge.
#include "core.h"

static const wchar_t* OLD = L"0000-00-00"; // older than the days that are kept: one sum of each
static std::map<wstring, std::map<wstring, int>> all;
static bool loaded = false;
int day_stamp(const SYSTEMTIME& t) { return t.wYear * 10000 + t.wMonth * 100 + t.wDay; }
static wstring stamp(const SYSTEMTIME& t) { return fmt(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); }
static int number(const wstring& d) { return d.size() == 10 ? _wtoi(d.c_str()) * 10000 + _wtoi(d.c_str() + 5) * 100 + _wtoi(d.c_str() + 8) : 0; }

int deed_points(const std::map<wstring, int>& day) { // what one day brings; more than enough does not bring more
    auto n = [&](const wchar_t* k) { auto i = day.find(k); return i == day.end() ? 0 : std::max(0, i->second); };
    return n(L"points") + std::min(4, n(L"focus")) * 2 + std::min(6, n(L"habit")) + (n(L"quran") ? 2 : 0);
}
static std::map<wstring, std::map<wstring, int>> parse(const wstring& t, const wstring& from) {
    std::map<wstring, std::map<wstring, int>> o;
    for (auto& raw : split(t, L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() != 3 || f[0].size() != 10 || f[1].empty()) continue;
        if (int n = _wtoi(f[2].c_str()); n > 0) o[f[0]][f[1]] += std::min(n, 1000000);
    }
    while (!o.empty()) { // too old: only the sums stay
        auto i = o.begin()->first == OLD ? std::next(o.begin()) : o.begin();
        if (i == o.end() || i->first >= from) break;
        auto day = i->second;
        o.erase(i);
        auto& s = o[OLD];
        s[L"points"] += deed_points(day);
        for (auto& [k, n] : day) if (k == L"tidy" || k.rfind(L"theme:", 0) == 0) s[k] = 1; else if (k != L"points" && k != L"habit" && k != L"quran" && k != L"focus") s[k] += n;
        s[L"turns"] += day.count(L"focus") ? day[L"focus"] : 0;
    }
    return o;
}
static wstring write(const std::map<wstring, std::map<wstring, int>>& m) {
    wstring o;
    for (auto& [d, v] : m) for (auto& [k, n] : v) if (n > 0) o += d + L"|" + k + fmt(L"|%d\n", n);
    return o;
}
static wstring file() { return data_dir() + L"\\deeds.txt"; }
const std::map<wstring, std::map<wstring, int>>& deeds() {
    if (!loaded && !demo) loaded = true, all = parse(wide(read_file(file())), stamp(day_plus(today(), -400)));
    return all;
}
bool deeds_on() { return cfg.b("pet.grow", false) || cfg.b("badge.on", false); }
void deed(const wstring& what, int n) {
    if (demo || !deeds_on()) return;
    deeds();
    wstring k = what;
    for (auto& c : k) if (c == L'|' || c == L'\n' || c == L'\r') c = L' ';
    int& v = all[stamp(today())][k];
    int now = std::max(0, v + n); // taken back, but it was done before this was switched on: nothing
    if (now == v) return;
    v = now, write_file(file(), utf8(write(all)));
    joy_deed();
}
int deeds_today(const wchar_t* what) { auto i = deeds().find(stamp(today())); if (i == deeds().end()) return 0; auto j = i->second.find(what); return j == i->second.end() ? 0 : j->second; }
int deeds_points(int from) { // since that day
    int s = 0;
    for (auto& [d, v] : deeds()) if (d == OLD || number(d) >= from) s += deed_points(v);
    return s;
}
int deeds_sum(const wchar_t* what, int from, int* days, int* most) {
    int s = 0, n = 0, top = 0;
    for (auto& [d, v] : deeds()) if (d == OLD || number(d) >= from) if (auto i = v.find(d == OLD && !wcscmp(what, L"focus") ? L"turns" : what); i != v.end() && i->second > 0) s += i->second, n += d != OLD, top = d == OLD ? top : std::max(top, i->second);
    if (days) *days = n;
    if (most) *most = top;
    return s;
}
int deeds_kinds(const wchar_t* begin, int from) { // how many different ones
    std::map<wstring, int> k;
    for (auto& [d, v] : deeds()) if (d == OLD || number(d) >= from) for (auto& [w, n] : v) if (n > 0 && w.rfind(begin, 0) == 0) k[w] = 1;
    return (int)k.size();
}
bool selftest_deeds() {
    auto m = parse(L"2026-12-31|focus|3\n2026-12-31|habit|2\n2026-12-31|quran|1\nrubbish\n2026-12-30|focus|9\n2026-12-30|focus|x\n2026-12-29|theme:A|1", L"2026-01-01");
    bool ok = m.size() == 3 && deed_points(m[L"2026-12-31"]) == 10 && deed_points(m[L"2026-12-30"]) == 8 && deed_points(m[L"2026-12-29"]) == 0;
    ok &= parse(write(m), L"2026-01-01") == m;
    auto o = parse(write(m), L"2026-12-31"); // two days are too old now: nothing of the growth is lost
    ok &= o.size() == 2 && o[OLD][L"points"] == 8 && o[OLD][L"turns"] == 9 && o[OLD][L"theme:A"] == 1 && deed_points(o[OLD]) == 8;
    auto p = parse(write(o), L"2027-02-01"); // and once more
    ok &= p.size() == 1 && p[OLD][L"points"] == 18 && p[OLD][L"turns"] == 12 && p[OLD][L"theme:A"] == 1 && !p[OLD].count(L"quran") && !p[OLD].count(L"habit");
    return ok;
}
