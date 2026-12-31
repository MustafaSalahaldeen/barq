// Start that learns by the hour: which programs are usually opened at this time of this day. Off until somebody switches it on.
// It keeps numbers only: the program, the hour of the week, how often, and all of it fades. No titles, no files, no times of day of a
// single opening. The file is often.txt; "forget everything" deletes it.
#include "core.h"
#include <set>

using Cells = std::map<int, float>;            // hour of the week (Sunday 0:00 is 0) -> how often, faded
struct Often { int day = 0; std::map<wstring, Cells> of; }; // day: of the last fading
static const float FADE = .97f;                // a day: half after three weeks
static const size_t MOST = 250;                // programs

static void often_fade(Often& o, int today_) {
    int n = std::clamp(today_ - o.day, 0, 400);
    if (today_ < o.day - 2 || !o.day) n = 0;   // the clock was wrong
    o.day = today_;
    if (!n) return;
    float k = powf(FADE, (float)n);
    for (auto& [w, c] : o.of) { for (auto& [h, v] : c) v *= k; std::erase_if(c, [](auto& x) { return x.second < .08f; }); }
    std::erase_if(o.of, [](auto& x) { return x.second.empty(); });
}
static void often_note(Often& o, const wstring& key, int hour, int today_) {
    if (key.empty() || hour < 0 || hour >= 168) return;
    often_fade(o, today_);
    if (o.of.size() >= MOST && !o.of.count(key)) { // the one used least makes room
        auto sum = [](const Cells& c) { float s = 0; for (auto& [h, v] : c) s += v; return s; };
        o.of.erase(std::min_element(o.of.begin(), o.of.end(), [&](auto& a, auto& b) { return sum(a.second) < sum(b.second); }));
    }
    auto& v = o.of[key][hour];
    v = std::min(v + 1, 12.f);
}
static float often_at(const Cells& c, int hour) { // how much this hour of the week is one of its hours
    float s = 0;
    const int d = hour / 24, h = hour % 24;
    auto rest = [](int x) { return x == 5 || x == 6; }; // Friday and Saturday
    for (auto& [k, v] : c) {
        int kd = k / 24, far_ = k % 24 - h;
        if (far_ < -12) far_ += 24, kd = (kd + 6) % 7; // around midnight: 0:00 is also 24:00 of the day before
        else if (far_ > 12) far_ -= 24, kd = (kd + 1) % 7;
        far_ = std::abs(far_);
        if (far_ > 2) continue;
        s += v * (far_ == 0 ? 1.f : far_ == 1 ? .55f : .15f) * (kd == d ? 1.f : rest(kd) == rest(d) ? .55f : .12f);
    }
    return s;
}
static vector<wstring> often_best(const Often& o, int hour, size_t most, const std::function<bool(const wstring&)>& may) {
    vector<std::pair<float, wstring>> v;
    for (auto& [w, c] : o.of) if (float s = often_at(c, hour); s >= 1.5f && may(w)) { // once is no habit
        float all = 0;
        for (auto& [h, x] : c) all += x;
        v.push_back({s * (.5f + .5f * std::min(1.f, 3 * s / all)), w}); // what belongs to this hour goes before what is opened all day long
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    vector<wstring> r;
    for (auto& x : v) if (r.size() < most) r.push_back(x.second);
    return r;
}
static string often_write(const Often& o) { // "day 20818", then "k|18:2.41 42:0.97"
    string s = "day " + std::to_string(o.day) + "\n";
    for (auto& [w, c] : o.of) { s += utf8(w) + "|"; for (auto& [h, v] : c) s += utf8(fmt(L"%d:%.2f ", h, v)); s += "\n"; }
    return s;
}
static Often often_read(const string& b) {
    Often o;
    if (b.size() > (4 << 20)) return o;
    for (auto& l : split(wide(b), L'\n')) {
        if (l.rfind(L"day ", 0) == 0) { o.day = std::max(0, _wtoi(l.c_str() + 4)); continue; }
        size_t p = l.rfind(L'|');
        if (p == wstring::npos || !p || o.of.size() >= MOST) continue;
        Cells c;
        for (auto& x : split(l.substr(p + 1), L' ')) if (size_t q = x.find(L':'); q != wstring::npos && q) {
            int h = _wtoi(x.c_str());
            float v = (float)_wtof(x.c_str() + q + 1);
            if (h >= 0 && h < 168 && v > 0 && v <= 12) c[h] = v;
        }
        if (!c.empty()) o.of[l.substr(0, p)] = c;
    }
    return o;
}

// ================================================================ what is opened
static bool on() { return !demo && cfg.b("often.on", false); }
static wstring file_() { return data_dir() + L"\\often.txt"; }
static Often now_;
static bool loaded = false, dirty = false;
static Often& it() { if (!loaded) loaded = true, now_ = often_read(read_file(file_())); return now_; }
static int day_of() { return (int)(clock_now() / 86400); }
static int hour_of() { auto t = today(); return t.wDayOfWeek * 24 + t.wHour; }
void often_tick(bool locked) { // a program that had no window a moment ago has been opened
    static std::set<wstring> were;
    static std::map<wstring, ULONGLONG> last;
    static ULONGLONG from = 0;
    static int soon = 0;
    if (!on()) { were.clear(), from = 0; return; }
    ULONGLONG t = GetTickCount64();
    std::set<wstring> are;
    for (auto& w : wins) are.insert(w.key);
    if (!from) from = t;
#ifdef BARQ_PROF
    const ULONGLONG quiet = 3000;
#else
    const ULONGLONG quiet = 90000; // what comes back by itself after signing in does not count
#endif
    if (!locked && t - from > quiet) for (auto& k : are) if (!were.count(k)) {
        auto& l = last[k];
        if (!l || t - l > 30 * 60000) often_note(it(), k, hour_of(), day_of()), dirty = true, soon = 20;
        l = t;
    }
    were = std::move(are);
    if (dirty && --soon <= 0) dirty = false, write_file(file_(), often_write(it()));
}
void often_end() { if (dirty && on()) dirty = false, write_file(file_(), often_write(it())); }
static void forget() { now_ = {}, loaded = true, dirty = false, DeleteFileW(file_().c_str()), settings_touch(); }
vector<App> often_now(size_t most) { // for Start, asked once when it opens. Not what is pinned (it has its place) nor what is open
    vector<App> o;
    if (!on()) return o;
    auto never = cfg.list("often.never", L"", L'|');
    std::map<wstring, const App*> m;
    for (auto& a : all_apps) m.emplace(a.key, &a);
    often_fade(it(), day_of());
    for (auto& k : often_best(it(), hour_of(), most, [&](const wstring& k) {
        return m.count(k) && !pinned(k) && std::find(never.begin(), never.end(), k) == never.end() && std::none_of(wins.begin(), wins.end(), [&](auto& w) { return w.key == k; }); })) o.push_back(*m[k]);
    return o;
}
void often_never(const wstring& key) {
    auto v = cfg.list("often.never", L"", L'|');
    std::erase_if(v, [](auto& x) { return trim(x).empty(); });
    if (std::find(v.begin(), v.end(), key) == v.end()) v.push_back(key), cfg.setlist("often.never", v, L'|');
}
void often_rows(Surface& u, Rows& s) {
    s.sw(T(L"Suggest what I usually open now", L"اقترح اللي بفتحه عادةً بهالوقت"), T(L"At the top of Start. It counts programs by the hour, on this PC only, and forgets slowly", L"فوق بقائمة ابدأ. بيعدّ البرامج حسب الساعة، على جهازك بس، وبينسى شوي شوي"), "often.on", false);
    if (!cfg.b("often.on", false)) return;
    int n = demo ? 12 : (int)it().of.size();
    Rc r = s.row(n ? fmt(T(L"It knows %d programs", L"بيعرف %d برنامج"), n) : wstring(T(L"It knows nothing yet", L"لسا ما بيعرف إشي")), T(L"Only the program, the hour of the week and how often", L"بس اسم البرنامج، وساعة الأسبوع، وكم مرة"), 58, 170, 0xE823);
    u.button(id("ofx"), {r.r() - 146, r.cy() - 18, 134, 36}, 0, T(L"Forget everything", L"انسى كل إشي"), forget);
    auto v = cfg.list("often.never", L"", L'|');
    vector<std::pair<wstring, std::function<void()>>> c;
    for (auto& k : v) if (!trim(k).empty()) {
        wstring name = k.substr(k.find_last_of(L'\\') + 1);
        for (auto& a : all_apps) if (a.key == k) name = a.name;
        c.push_back({name + L"  \u00D7", [k] { auto w = cfg.list("often.never", L"", L'|'); std::erase(w, k), cfg.setlist("often.never", w, L'|'); }});
    }
    if (!c.empty()) u.text(T(L"Never suggested (click to allow again)", L"ما بينقترحوا (اكبس لترجّعهم)"), {s.x + 4, s.y, s.w, 22}, 12.5f, th.dim), s.y += 26, s.chips(c, id("ofc"));
}

bool selftest_often() {
    auto any = [](const wstring&) { return true; };
    const int D = 20000, mon9 = 1 * 24 + 9, tue9 = 2 * 24 + 9, fri9 = 5 * 24 + 9, mon21 = 1 * 24 + 21;
    Often o;
    often_note(o, L"mail", mon9, D);
    bool ok = often_best(o, mon9, 5, any).empty(); // once is no habit
    for (int i = 1; i < 5; ++i) often_note(o, L"mail", (1 + i % 4) * 24 + 9, D + i);
    for (int i = 0; i < 14; ++i) often_note(o, L"game", (i % 7) * 24 + 21, D + 4 + i);
    for (int i = 0; i < 4; ++i) often_note(o, L"film", 5 * 24 + 22, D + 18);
    ok &= often_best(o, tue9, 5, any) == vector<wstring>{L"mail"} && often_best(o, mon21, 5, any) == vector<wstring>{L"game"} && often_best(o, 3 * 24 + 3, 5, any).empty();
    ok &= often_best(o, fri9, 5, any).empty(); // work, and Friday
    auto f = often_best(o, 5 * 24 + 22, 5, any);
    ok &= f.size() == 2 && f[0] == L"film"; // what belongs to this evening first
    ok &= often_best(o, 5 * 24 + 22, 1, any).size() == 1 && often_best(o, tue9, 5, [](auto&) { return false; }).empty();
    Often b = often_read(often_write(o));
    ok &= b.day == o.day && b.of.size() == 3 && std::abs(often_at(b.of[L"game"], mon21) - often_at(o.of[L"game"], mon21)) < .05f;
    float before = often_at(o.of[L"mail"], tue9);
    often_fade(o, o.day + 23);
    ok &= std::abs(often_at(o.of[L"mail"], tue9) / before - .5f) < .02f;
    often_fade(o, 3);
    ok &= o.of.size() == 3; // a clock that went back takes nothing away
    often_fade(o, D), often_fade(o, D + 390);
    ok &= o.of.empty();
    for (auto* s : {"", "rubbish", "day x\n|1:2\nk|\nk|a:b 999:3 5:-1 5:99", "day 5"}) ok &= often_read(s).of.empty();
    for (int i = 0; i < 400; ++i) often_note(o, std::to_wstring(i), i % 168, D);
    return ok && o.of.size() == MOST && often_at({{0, 1.f}}, 23) < .2f && often_at({{0, 1.f}}, 24 * 6 + 23) > .5f; // Sunday 0:00 belongs to the night of Saturday
}
#ifdef BARQ_PROF
void test_often(int n) { // 0 the state as a file, 1 forget, 2 written now, 3 the first programs of the list become habits of now
    if (n == 0) { string s = often_write(it()); for (auto& a : often_now(7)) s += "now: " + utf8(a.key) + "\n"; write_file(data_dir() + L"\\often_now.txt", s); }
    if (n == 1) forget();
    if (n == 2) often_end();
    if (n == 3) for (size_t i = 0, k = 0; i < all_apps.size() && k < 5; i += 23) if (!pinned(all_apps[i].key)) { ++k; for (int j = 0; j < 4 + (int)k; ++j) often_note(it(), all_apps[i].key, hour_of(), day_of()); }
}
#endif
