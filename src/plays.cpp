// How the time in games was spent: sessions, the longest one, the last one, and four weeks at a glance. The time itself is counted
// in handy.cpp; both share played.txt: "day|file|name|seconds", since 0.9.0 followed by "|sessions|longest|when the last one ended".
// Lines from before that stay readable: they count as one session whose length is not known. And a word after a long time, if wanted.
#include "core.h"

static wstring stamp(const SYSTEMTIME& t) { return fmt(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); }
static wstring file_() { return data_dir() + L"\\played.txt"; }
wstring plays_key(const wstring& s) { wstring o; for (wchar_t c : lower(s)) if (iswalnum(c)) o += c; return o; }

string plays_put(const string& old, const wstring& day, const wstring& exe, const wstring& name, int sec, const wstring& clock) { // one more session
    wstring o;
    bool found = false;
    for (auto& raw : split(wide(old), L'\n')) {
        wstring l = trim(raw);
        auto f = split(l, L'|');
        if (!found && f.size() >= 4 && f[0] == day && f[1] == exe) {
            int n = f.size() >= 7 ? std::max(1, _wtoi(f[4].c_str())) : 1, longest = f.size() >= 7 ? _wtoi(f[5].c_str()) : 0;
            l = day + L"|" + exe + L"|" + name + fmt(L"|%d|%d|%d|", _wtoi(f[3].c_str()) + sec, n + 1, std::max(longest, sec)) + clock, found = true;
        }
        if (!l.empty()) o += l + L"\n";
    }
    if (!found) o += day + L"|" + exe + L"|" + name + fmt(L"|%d|1|%d|", sec, sec) + clock + L"\n";
    return utf8(o);
}
vector<PlaySum> plays_sum(const wstring& all, const SYSTEMTIME& now) { // the longest played of the last weeks first
    std::map<wstring, int> at;
    for (int i = 0; i < PLAY_DAYS; ++i) at[stamp(day_plus(now, i - PLAY_DAYS + 1))] = i;
    std::map<wstring, PlaySum> m;
    for (auto& raw : split(all, L'\n')) {
        auto f = split(trim(raw), L'|');
        int s = f.size() >= 4 ? _wtoi(f[3].c_str()) : 0;
        if (s <= 0 || s > 86400 * 2 || f[0].size() != 10) continue;
        auto& p = m[lower(f[1])];
        bool full = f.size() >= 7;
        p.exe = f[1], p.all += s, p.n += full ? std::clamp(_wtoi(f[4].c_str()), 1, 1440) : 1;
        p.longest = std::max(p.longest, full ? std::clamp(_wtoi(f[5].c_str()), 0, s) : 0);
        if (f[0] >= p.last) p.last = f[0], p.clock = full && f[6].size() == 5 ? f[6] : L"", p.name = f[2];
        if (auto i = at.find(f[0]); i != at.end()) p.day[i->second] += s, p.weeks += s;
    }
    vector<PlaySum> v;
    for (auto& [k, p] : m) v.push_back(p);
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.weeks != b.weeks ? a.weeks > b.weeks : a.last > b.last; });
    return v;
}
vector<PlaySum> plays_all() {
    if (!demo) return plays_sum(wide(read_file(file_())), today());
    PlaySum a{L"Rocket League", L"a.exe"}, b{L"Minecraft", L"b.exe"};
    for (int i = 0; i < PLAY_DAYS; ++i) a.weeks += a.day[i] = i % 3 ? 1800 + i * 90 : 0, b.weeks += b.day[i] = i % 7 == 4 ? 5400 : 0;
    a.n = 31, a.longest = 7900, a.last = b.last = stamp(today()), b.n = 9, b.longest = 5400, a.all = a.weeks, b.all = b.weeks;
    return {a, b};
}
static wstring sessions_text(int n) { return ar ? n == 1 ? L"جلسة وحدة" : n == 2 ? L"جلستين" : fmt(n <= 10 ? L"%d جلسات" : L"%d جلسة", n) : fmt(n == 1 ? L"%d session" : L"%d sessions", n); }
static wstring dur(int s) { return span_text(std::max(1, s - 59)); }
static wstring day_word(const wstring& d) {
    if (d == stamp(today())) return T(L"today", L"اليوم");
    if (d == stamp(day_plus(today(), -1))) return T(L"yesterday", L"مبارح");
    SYSTEMTIME t{(WORD)_wtoi(d.c_str()), (WORD)_wtoi(d.c_str() + 5), 0, (WORD)_wtoi(d.c_str() + 8)};
    wchar_t b[64]{};
    GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &t, L"d MMMM", b, 64, nullptr);
    return b;
}
wstring plays_words(const PlaySum& p) { // "12 sessions · longest 2 h 10 min · last yesterday 21:40"
    wstring o = sessions_text(p.n);
    if (p.longest) o += T(L"  ·  longest ", L"  ·  أطول وحدة ") + dur(p.longest);
    o += T(L"  ·  last ", L"  ·  آخر مرة ") + day_word(p.last);
    if (p.clock.size() == 5) o += L" " + clock_text(_wtoi(p.clock.c_str()) * 60 + _wtoi(p.clock.c_str() + 3));
    return o;
}
static void drop(const wstring& exe) { // of one game, or all of it
    if (exe.empty()) { DeleteFileW(file_().c_str()); return; }
    wstring o;
    for (auto& raw : split(wide(read_file(file_())), L'\n')) if (auto f = split(trim(raw), L'|'); f.size() >= 4 && lower(f[1]) != lower(exe)) o += trim(raw) + L"\n";
    write_file(file_(), utf8(o));
}
void plays_bars(Surface& u, Rc r, const vector<PlaySum>& v, const wstring& only, bool tips) { // a bar for each day; only: this game bright, the rest pale
    int sum[PLAY_DAYS]{}, one[PLAY_DAYS]{}, top = 1;
    for (auto& p : v) for (int i = 0; i < PLAY_DAYS; ++i) { sum[i] += p.day[i]; if (only.empty() || p.exe == only) one[i] += p.day[i]; }
    for (int s : sum) top = std::max(top, s);
    float step = r.w / PLAY_DAYS, bw = step * .62f;
    for (int i = 0; i < PLAY_DAYS; ++i) {
        float x = r.x + i * step + (step - bw) / 2, rad = std::min(4.f, bw / 2) * th.radius;
        uint64_t k = id("plbar", i);
        auto bar = [&](int s, Col c) { if (s > 0) { float h = std::max(3.f, r.h * s / top); u.fill({x, r.b() - h, bw, h}, std::min(rad, h / 2), c); } };
        u.fill({x, r.b() - 2, bw, 2}, 1, th.fill2);
        if (!only.empty()) bar(sum[i], th.fill2);
        bar(one[i], tips && u.over(k) ? mix(th.accent, th.text, .3f) : th.accent);
        if (tips) u.hit(k, {r.x + i * step, r.y, step, r.h}, nullptr, CLICK, day_word(stamp(day_plus(today(), i - PLAY_DAYS + 1))) + L": " + (one[i] ? dur(one[i]) : wstring(T(L"nothing", L"ولا إشي"))));
    }
}

// ================================================================ the window
namespace {
struct PlaysWin : WinFrame {
    vector<PlaySum> v;
    wstring only, sure; // the game that is looked at; what was asked to be deleted, "*": everything
    PlaysWin() : WinFrame(0xE916, T(L"Game sessions", L"جلسات اللعب")) { read(); }
    void read() { v = plays_all(), sure.clear(); if (std::none_of(v.begin(), v.end(), [&](auto& p) { return p.exe == only; })) only.clear(); touch(); }
    void closed() override;
    void paint() override {
        Rc r = frame_();
        if (v.empty()) {
            glyph(0xE7FC, {r.x, r.cy() - 70, r.w, 50}, 34, th.dim);
            text(cfg.b("game.log", true) ? T(L"Nothing yet. After the next game of a minute or more it stands here.", L"لسا ما في إشي. بعد أول لعبة بتلعبها دقيقة أو أكثر بتلاقيها هون.") : T(L"Play time is not written down. You can switch that on in the settings, on the page Games.", L"وقت اللعب مش عم ينحفظ. بتقدر تشغّله من الإعدادات، صفحة الألعاب."), {r.x + 60, r.cy() - 10, r.w - 120, 60}, 14, th.dim, CENTER, 400, TF_WRAP);
            return;
        }
        int weeks = 0, n7 = 0, longest = 0;
        for (auto& p : v) if (only.empty() || p.exe == only) { weeks += p.weeks, longest = std::max(longest, p.longest); for (int i = PLAY_DAYS - 7; i < PLAY_DAYS; ++i) n7 += p.day[i]; }
        Rc c{r.x, r.y, r.w, 206};
        fill(c, 18 * th.radius, th.fill);
        struct { const wchar_t* t; int s; } big[] = {{T(L"Last four weeks", L"آخر أربع أسابيع"), weeks}, {T(L"Last seven days", L"آخر سبع أيام"), n7}, {T(L"Longest session", L"أطول جلسة"), longest}};
        for (int i = 0; i < 3; ++i) {
            float w = (c.w - 36) / 3, x = c.x + 18 + i * w;
            text(big[i].t, {x, c.y + 12, w, 20}, 12.5f, th.dim), text(big[i].s >= 60 ? dur(big[i].s) : L"-", {x, c.y + 31, w, 28}, 20, i ? th.text : th.accent, LEFT, 700);
        }
        Rc g{c.x + 18, c.y + 74, c.w - 36, 96};
        plays_bars(*this, g, v, only, true);
        for (int i = 0; i < 4; ++i) { // the first day of every week
            SYSTEMTIME d = day_plus(today(), i * 7 - PLAY_DAYS + 1);
            text(fmt(L"\u200E%d/%d", d.wDay, d.wMonth), {g.x + g.w / 4 * i, g.b() + 6, 80, 18}, 11.5f, th.dim);
        }
        text(T(L"today", L"اليوم"), {g.r() - 80, g.b() + 6, 80, 18}, 11.5f, th.dim, RIGHT);
        Rc list{r.x, c.b() + 12, r.w, r.b() - c.b() - 12 - 54};
        size_t from = hits.size();
        clip(list);
        const float rh = 62;
        float y = list.y - to(id("scroll"), scroll, 24);
        for (auto& p : v) {
            Rc q{list.x, y, list.w, rh - 6};
            y += rh;
            if (q.b() < list.y || q.y > list.b()) continue;
            uint64_t k = idw("plrow", p.exe), kx = idw("plx", p.exe);
            float o = std::max(hov(k), hov(kx));
            bool on = only == p.exe;
            fill(q, 14 * th.radius, mix(th.fill, th.fill2, o));
            if (on) stroke(q.in(.75f), 14 * th.radius, fade(th.accent, .8f), 1.5f);
            glyph(0xE7FC, {q.x + 14, q.y, 24, q.h}, 17, on ? th.accent : th.dim);
            text(p.name, {q.x + 50, q.y + 8, q.w - 230, 21}, 14, th.text, LEFT, 600);
            text(plays_words(p), {q.x + 50, q.y + 29, q.w - 200, 19}, 12, th.dim);
            hit(k, q, [this, e = p.exe](const Ev&) { only = only == e ? L"" : e, sure.clear(); }, CLICK, T(L"Only this one in the picture above", L"بس هاي بالرسمة اللي فوق"));
            bool ask = sure == p.exe;
            if (ask) button(kx, {q.r() - 132, q.y + 10, 120, 36}, 0xE74D, T(L"Delete it?", L"أمسحها؟"), [this, e = p.exe] { drop(e), read(), settings_touch(); }, true);
            else {
                text(p.weeks >= 60 ? dur(p.weeks) : L"-", {q.r() - 152, q.y, 100, q.h - 1}, 15, th.accent, RIGHT, 700);
                iconbtn(kx, {q.r() - 44, q.cy() - 16, 32, 32}, 0xE74D, [this, e = p.exe] { sure = e; }, T(L"Delete what is kept of this game", L"امسح المحفوظ عن هاللعبة"), 12);
            }
        }
        unclip(), trim_hits(from, list);
        most = std::max(0.f, v.size() * rh - 6 - list.h), scroll = std::min(scroll, most), bar_(list, scroll);
        button(id("plall"), {r.x, r.b() - 40, 220, 38}, 0xE74D, sure == L"*" ? T(L"Really delete all of it?", L"أكيد أمسحه كله؟") : T(L"Delete all of it", L"امسحه كله"), [this] { if (sure != L"*") { sure = L"*"; return; } drop(L""), read(), settings_touch(); });
        text(T(L"Kept on this PC only. The games keep their own counts.", L"محفوظ عهالجهاز بس. والألعاب إلها عدّاداتها."), {r.x + 236, r.b() - 40, r.w - 240, 38}, 12.5f, th.dim);
    }
};
}
static PlaysWin* win = nullptr;
void PlaysWin::closed() { dead = true; if (win == this) win = nullptr; }
void plays_open(const wstring& exe) {
    if (!win) win = new PlaysWin, win->start(640, 680, T(L"Game sessions", L"جلسات اللعب"));
    win->only = exe, win->read(), win->show(true), activate(win->h);
}
void plays_changed() { if (win) win->read(); } // a session has ended

// ================================================================ a word after a long time
namespace {
struct Rest { // never more often than every 30 minutes, whatever is played and however it is set
    ULONGLONG said = 0;
    double at = 0; // so much had been played then
    bool ask(double sec, double after, ULONGLONG now) {
        if (sec < at) at = 0; // another session
        if (after < 60 || sec < after || (at > 0 && sec - at < 1800) || (said && now - said < 1800000)) return false;
        return said = now, at = sec, true;
    }
};
}
void plays_tick() {
    static Rest rest;
    if (demo || !play.on || !cfg.b("game.rest", false)) return;
    if (!rest.ask(play.sec, std::clamp(cfg.f("game.rest.min", 60), 15.f, 300.f) * 60, GetTickCount64())) return;
    banner_show(L"\u2615", fmt(T(L"You have played for %s", L"صارلك بتلعب %s"), span_text((int)play.sec - 59).c_str()), T(L"A little break? Some water, and look into the distance", L"شو رأيك باستراحة صغيرة؟ اشرب مي وطلّع لبعيد"), 7000, true);
}
void plays_rows(Surface& u, Rows& s) {
    s.sw(T(L"Remind me to take a break", L"ذكّرني أرتاح"), T(L"A small note over the game for a few seconds. It never closes or pauses anything.", L"ملاحظة صغيرة فوق اللعبة لكم ثانية. ما بتسكّر ولا بتوقّف إشي."), "game.rest", false);
    if (cfg.b("game.rest", false)) s.num(T(L"After", L"بعد"), T(L"Minutes in one go. Then at most every half hour.", L"دقيقة ورا بعض. وبعدها كل نص ساعة بالكثير."), "game.rest.min", 15, 300, 60, L"%.0f", 15);
    u.button(id("playsopen"), {s.x, s.y, 240, 38}, 0xE916, T(L"Sessions and weeks", L"الجلسات والأسابيع"), [] { plays_open(); }), s.y += 46;
}
#ifdef BARQ_PROF
void test_plays(int n) { if (n == 0) plays_open(); else if (n == 1 && win) win->only = win->v.empty() ? L"" : win->v[0].exe, win->touch(); }
#endif

bool selftest_plays() {
    string old = "2026-12-30|rl.exe|Rocket League|3000\n2026-11-01|mc.exe|Minecraft|600\nbad\n2026-12-31|x.exe||x\n"; // as 0.8.0 wrote it
    string a = plays_put(old, L"2026-12-30", L"rl.exe", L"Rocket League", 1200, L"21:40"), b = plays_put(a, L"2026-12-31", L"rl.exe", L"Rocket League", 5000, L"09:05");
    b = plays_put(b, L"2026-12-31", L"rl.exe", L"Rocket League", 700, L"23:59");
    SYSTEMTIME now{2026, 12, 4, 31};
    auto v = plays_sum(wide(b), now);
    bool ok = v.size() == 2 && v[0].name == L"Rocket League" && v[0].n == 4 && v[0].longest == 5000 && v[0].all == 9900 && v[0].weeks == 9900 && v[0].day[PLAY_DAYS - 1] == 5700 && v[0].day[PLAY_DAYS - 2] == 4200 && v[0].clock == L"23:59" && v[0].last == L"2026-12-31";
    ok &= v.size() == 2 && v[1].weeks == 0 && v[1].n == 1 && !v[1].longest && v[1].clock.empty();
    for (auto* x : {"", "|||", "2026-12-31|a|b|-5|1|1|x", "2026-12-31|a|b|99999999999|1|1|1", "2026-12-31||||||||", "2026|a|b|60"}) ok &= plays_sum(wide(x), now).empty();
    auto w = plays_sum(L"2026-12-31|a|b|60|-7|999999|zz", now);
    ok &= w.size() == 1 && w[0].n == 1 && w[0].longest == 60 && w[0].clock.empty();
    ok &= plays_key(L"Rocket League®") == plays_key(L"rocket-league");
    Rest r;
    ok &= !r.ask(3599, 3600, 1000) && r.ask(3600, 3600, 2000) && !r.ask(3700, 3600, 102000) && !r.ask(5399, 3600, 1801000) && r.ask(5402, 3600, 1804000);
    ok &= !r.ask(900, 900, 1900000) && r.ask(1000, 900, 3700000) && !r.ask(9000, 0, 99999999); // another game right after it: half an hour of peace all the same
    return ok;
}
