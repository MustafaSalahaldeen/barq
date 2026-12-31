// Rules: "when this happens, do that". There are none until somebody makes one.
// What happens comes from what Barq watches anyway. Only for rules about programs Windows is asked which ones run,
// every five seconds. A rule runs at most once a minute, all of them together ten times a minute, and what
// ends the work on the PC asks first and waits a minute.
#include "core.h"
#include <powrprof.h>
#include <set>

namespace { struct Load { DWORD pid; ULONGLONG born, time; double mem; wstring image; }; } // tasks.cpp
bool loads_now(vector<Load>& v);

namespace {
struct Rule { bool on = true; wstring when, arg; App a; bool operator==(const Rule& o) const { return when == o.when && arg == o.arg && a.target == o.a.target && a.args == o.a.args; } };
constexpr size_t MOST = 20;
struct When { const wchar_t* id; const wchar_t *en, *arb; wchar_t icon; };
const When whens[] = {
    {L"open", L"a program starts", L"برنامج يفتح", 0xE768}, {L"close", L"a program closes", L"برنامج يسكّر", 0xE711}, {L"device", L"a device connects", L"جهاز ينشبك", 0xE7F6}, {L"time", L"a time comes", L"تصير الساعة", 0xE823},
    {L"net", L"a network is there", L"أتصل بشبكة", 0xE701}, {L"low", L"the battery is low", L"البطارية توطى", 0xEBAE}, {L"mains", L"the charger is in", L"ينشبك الشاحن", 0xE83E}, {L"game", L"a game starts", L"تبدأ لعبة", 0xE7FC}, {L"gameend", L"the game is over", L"تخلص اللعبة", 0xE7FC},
    {L"idle", L"nobody is there", L"ما حدا يلمس الجهاز", 0xE708}, {L"unlock", L"I unlock the PC", L"أفتح قفل الجهاز", 0xE785}};
}
static wstring exe_of(wstring s) { // "C:\x\Discord.exe", "discord": how it is called among what runs
    s = lower(trim(s)), s = s.substr(s.find_last_of(L"\\/") + 1);
    if (!s.empty() && !s.ends_with(L".exe")) s += L".exe";
    return s == L".exe" ? L"" : s;
}
static bool arg_ok(const wstring& w, const wstring& a) {
    if (w == L"open" || w == L"close") return exe_of(a) == a && a.size() > 4;
    if (w == L"time") {
        int h, m, n = 0;
        if (swscanf_s(a.c_str(), L"%2d:%2d,%n", &h, &m, &n) != 2 || !n || h < 0 || h > 23 || m < 0 || m > 59 || n >= (int)a.size()) return false;
        return a.find_first_not_of(L"0123456", n) == wstring::npos;
    }
    if (w == L"net") return !a.empty();
    if (w == L"low") return _wtoi(a.c_str()) >= 5 && _wtoi(a.c_str()) <= 95;
    if (w == L"idle") return _wtoi(a.c_str()) >= 1 && _wtoi(a.c_str()) <= 240;
    return w == L"device" || a.empty();
}
static wstring clean(wstring s) { for (auto& c : s) if (c == L'>' || c == L'|' || c < 32) c = L' '; return trim(s); }
static vector<Rule> rules_read(const wstring& s) { // 1>open>discord.exe>name >target >key >arguments|...
    vector<Rule> v;
    for (auto& e : split(s, L'|')) {
        size_t a = e.find(L'>'), b = a == wstring::npos ? a : e.find(L'>', a + 1), c = b == wstring::npos ? b : e.find(L'>', b + 1);
        if (c == wstring::npos || v.size() >= MOST) continue;
        Rule r{e.substr(0, a) == L"1", e.substr(a + 1, b - a - 1), e.substr(b + 1, c - b - 1)};
        auto d = apps_read(e.substr(c + 1));
        if (d.size() != 1 || std::none_of(std::begin(whens), std::end(whens), [&](auto& w) { return r.when == w.id; }) || !arg_ok(r.when, r.arg)) continue;
        r.a = d[0], v.push_back(r);
    }
    return v;
}
static wstring rules_write(const vector<Rule>& v) {
    wstring o;
    for (auto& r : v) o += (o.empty() ? L"" : L"|") + wstring(r.on ? L"1>" : L"0>") + r.when + L">" + clean(r.arg) + L">" + apps_write({r.a});
    return o;
}

// ================================================================ in words
static wstring iso(const wstring& s) { return ar ? L"\u2068" + s + L"\u2069" : s; } // a name inside a sentence of the other direction
static wstring nice(const wstring& exe) {
    for (auto& w : wins) if (w.key.ends_with(L"\\" + exe)) return app_name(w);
    wstring n = exe.substr(0, exe.size() > 4 ? exe.size() - 4 : exe.size());
    if (!n.empty()) n[0] = towupper(n[0]);
    return n;
}
static const wchar_t* day_name(int d) { static const wchar_t *e[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"}, *a[] = {L"أحد", L"اثنين", L"ثلاثاء", L"أربعاء", L"خميس", L"جمعة", L"سبت"}; return T(e[d], a[d]); }
static wstring days_words(const wstring& d) {
    if (d.size() >= 7) return T(L"every day", L"كل يوم");
    if (d == L"01234") return T(L"Sunday to Thursday", L"من الأحد للخميس");
    if (d == L"56") return T(L"Friday and Saturday", L"الجمعة والسبت");
    wstring o;
    for (wchar_t c : d) o += (o.empty() ? L"" : T(L", ", L"، ")) + wstring(day_name(c - L'0'));
    return o;
}
static wstring when_words(const Rule& r) {
    auto& w = r.when;
    if (w == L"open") return fmt(T(L"When %s starts", L"لما يفتح %s"), iso(nice(r.arg)).c_str());
    if (w == L"close") return fmt(T(L"When %s closes", L"لما يسكّر %s"), iso(nice(r.arg)).c_str());
    if (w == L"device") return r.arg.empty() ? T(L"When headphones or a Bluetooth device connect", L"لما تنشبك سماعة أو جهاز بلوتوث") : fmt(T(L"When %s connects", L"لما ينشبك %s"), iso(r.arg).c_str());
    if (w == L"time") { wstring d = r.arg.substr(r.arg.find(L',') + 1); return fmt(T(L"At %s, %s", L"الساعة %s، %s"), clock_text(_wtoi(r.arg.c_str()) * 60 + _wtoi(r.arg.c_str() + r.arg.find(L':') + 1)).c_str(), days_words(d).c_str()); }
    if (w == L"net") return fmt(T(L"When the network %s is there", L"لما أتصل بشبكة %s"), iso(r.arg).c_str());
    if (w == L"low") return fmt(T(L"When the battery falls to %d%%", L"لما البطارية توصل %d%%"), _wtoi(r.arg.c_str()));
    if (w == L"mains") return T(L"When the charger is plugged in", L"لما ينشبك الشاحن");
    if (w == L"game") return T(L"When a game starts", L"لما تبدأ لعبة");
    if (w == L"gameend") return T(L"When the game is over", L"لما تخلص اللعبة");
    if (w == L"idle") return fmt(T(L"When nobody touches the PC for %d min", L"لما ما حدا يلمس الجهاز %d دقيقة"), _wtoi(r.arg.c_str()));
    return T(L"When I unlock the PC", L"لما أفتح قفل الجهاز");
}
static const std::pair<const wchar_t*, std::pair<const wchar_t*, const wchar_t*>> looks[] = {{L"glass", {L"Glass", L"زجاج"}}, {L"black", {L"Black", L"أسود"}}, {L"light", {L"Light", L"فاتح"}}, {L"neon", {L"Neon", L"نيون"}}};
static bool begins(const wstring& s, const wchar_t* w) { return s.rfind(w, 0) == 0; }
static wstring do_words(const App& a) {
    if (begins(a.target, L"note:")) return T(L"say: ", L"احكيلي: ") + iso(a.target.substr(5));
    if (begins(a.target, L"order:")) { wstring n, s; wchar_t i; bool sure; return order_typed(a.target.substr(6), n, s, i, sure) ? n : iso(a.target.substr(6)); }
    if (a.target == L"set:hush1") return T(L"Barq keeps quiet", L"برق ما يزعجني");
    if (a.target == L"set:hush0") return T(L"Barq may speak again", L"برق يرجع يحكي");
    if (begins(a.target, L"set:look:")) for (auto& [k, n] : looks) if (a.target.substr(9) == k) return wstring(T(L"the look: ", L"الشكل: ")) + T(n.first, n.second);
    if (begins(a.target, L"barq:")) return act_name(a);
    return fmt(T(L"open %s", L"افتح %s"), iso(act_name(a)).c_str());
}
static bool do_ok(const App& a) {
    if (begins(a.target, L"note:")) return a.target.size() > 5;
    if (begins(a.target, L"order:")) { wstring n, s; wchar_t i; bool sure; return order_typed(a.target.substr(6), n, s, i, sure) && order_power(a.target.substr(6)) != 4; } // signing out loses work without a question
    return !a.target.empty();
}
static int power_of(const App& a) { return a.target == L"barq:sleep" ? 1 : begins(a.target, L"order:") ? order_power(a.target.substr(6)) : -1; }
static wchar_t when_icon(const wstring& w) { for (auto& x : whens) if (w == x.id) return x.icon; return 0; }

// ================================================================ how often
namespace {
struct Gate { // against rules that wake each other, and against floods
    std::map<wstring, ULONGLONG> last;
    vector<ULONGLONG> all;
    ULONGLONG shut = 0;
    enum { GO, SOON, FLOOD, SHUT };
    int ask(const wstring& k, ULONGLONG t) {
        if (t < shut) return SHUT;
        if (auto i = last.find(k); i != last.end() && t - i->second < 60000) return SOON;
        std::erase_if(all, [&](ULONGLONG x) { return t - x >= 60000; });
        if (all.size() >= 10) return shut = t + 600000, FLOOD;
        return last[k] = t, all.push_back(t), GO;
    }
};
struct Runs { // which programs came and went
    std::set<wstring> was;
    bool first = true;
    void take(const std::set<wstring>& now, vector<wstring>& came, vector<wstring>& went) {
        if (!first) {
            for (auto& x : now) if (!was.count(x)) came.push_back(x);
            for (auto& x : was) if (!now.count(x)) went.push_back(x);
        }
        first = false, was = now;
    }
};
}
static vector<Rule> rules;
static Gate gate;
static Runs runs;
static std::map<wstring, wstring> ran; // when each of them did something last
static wstring key_of(const Rule& r) { return r.when + L">" + r.arg + L">" + r.a.target + L">" + r.a.args; }
namespace { struct RulesWin; }
static RulesWin* win = nullptr;
static void win_touch();
static void act(const Rule& r, bool tried) {
    wstring w = do_words(r.a);
    ran[key_of(r)] = time_text();
    if (int p = power_of(r.a); p >= 0) { // never at once
        if (p == 4 || off_left()) return;
        off_in(1, p);
        Note n{L"", 0xE7E8, off_words(), when_words(r), rgb(0xff8a5c)};
        return note_ask(n, 58000, {{T(L"Stop that", L"وقّفها"), [] { note_drop(), off_cancel(); }, true}, {T(L"Fine", L"تمام"), note_drop}}, note_drop);
    }
    if (begins(r.a.target, L"note:")) return note_say({L"", 0xE70B, r.a.target.substr(5), when_words(r), {0, 0, 0, 0}, true}, 12000, true);
    if (tried || cfg.b("rules.say", true)) note_say({L"", 0xE945, w, when_words(r), {0, 0, 0, 0}, tried, [] { rules_open(); }}, 3500);
    if (begins(r.a.target, L"order:")) return order_go(r.a.target.substr(6));
    if (begins(r.a.target, L"set:hush")) return cfg.set("mode.hush", r.a.target.back() == L'1');
    if (begins(r.a.target, L"set:look:")) return cfg.set("look.style", r.a.target.substr(9));
    if (!begins(r.a.target, L"barq:") && only_said(L"open " + r.a.target)) return;
    act_go(r.a);
}
static void happens(const wchar_t* when, const std::function<bool(const wstring&)>& fits = nullptr) {
    if (!cfg.b("rules.on", true)) return;
    auto v = rules; // a rule may change the settings
    for (auto& r : v) {
        if (!r.on || r.when != when || (fits && !fits(r.arg))) continue;
        int g = gate.ask(key_of(r), GetTickCount64());
        if (g == Gate::FLOOD) note_say({L"", 0xE7BA, T(L"Too many rules at once", L"قواعد كثيرة مرة وحدة"), T(L"They rest for ten minutes", L"رح يرتاحوا عشر دقايق"), rgb(0xf5a524), true, [] { rules_open(); }}, 8000);
        if (g == Gate::GO) act(r, false), win_touch();
    }
}
static bool wanted(const wchar_t* w) { return cfg.b("rules.on", true) && std::any_of(rules.begin(), rules.end(), [&](auto& r) { return r.on && r.when == w; }); }

// ================================================================ what happens
static wstring net_was;
static bool net_known = false;
void rules_changed(const string& k) {
    if (!k.empty() && k != "rules.list" && k != "rules.on") return;
    rules = rules_read(cfg.s("rules.list"));
    if (!wanted(L"open") && !wanted(L"close")) runs = {};
    if (!wanted(L"net")) net_known = false;
    settings_touch(), win_touch();
}
void rules_net() { if (wanted(L"net")) radios_get(); } // the answer is looked at in the next second
void rules_device(const wstring& n) {
    if (demo || n.empty()) return;
    happens(L"device", [&](const wstring& a) { return a.empty() || lower(n).find(lower(a)) != wstring::npos; });
}
static void look_programs() {
    static bool busy = false;
    static ULONGLONG at = 0;
    ULONGLONG t = GetTickCount64();
    if (busy || t - at < (play.on ? 14900u : 4900u)) return;
    busy = true, at = t;
    bg([] {
        PROF("rules");
        vector<Load> v;
        bool ok = loads_now(v);
        std::set<wstring> now;
        for (auto& l : v) now.insert(lower(l.image));
        ui([ok, now] {
            busy = false;
            if (!ok || (!wanted(L"open") && !wanted(L"close"))) return;
            vector<wstring> came, went;
            runs.take(now, came, went);
            for (auto& x : came) happens(L"open", [&](const wstring& a) { return a == x; });
            for (auto& x : went) happens(L"close", [&](const wstring& a) { return a == x; });
        });
    });
}
void rules_tick(bool locked) {
    static bool was_locked = false, was_game = false, was_plug = true, was_low = false, was_idle = false, bat_known = false;
    static int minute = -1;
    static vector<wstring> had;
    static bool had_known = false;
    if (demo || rules.empty()) return;
    if (locked) { was_locked = true; return; } // nobody could call anything off
    if (was_locked) was_locked = false, happens(L"unlock");
    bool game = play.on || !play.path.empty();
    if (game != was_game) was_game = game, happens(game ? L"game" : L"gameend");
    SYSTEMTIME s;
    GetLocalTime(&s);
    if (int m = s.wHour * 60 + s.wMinute; m != minute) {
        bool first = minute < 0;
        minute = m;
        if (!first) happens(L"time", [&](const wstring& a) { return _wtoi(a.c_str()) * 60 + _wtoi(a.c_str() + a.find(L':') + 1) == m && a.find((wchar_t)(L'0' + s.wDayOfWeek), a.find(L',')) != wstring::npos; });
    }
    if (wanted(L"idle")) {
        LASTINPUTINFO li{sizeof li};
        GetLastInputInfo(&li);
        DWORD ms = GetTickCount() - li.dwTime;
        if (ms < 60000) was_idle = false;
        else if (!was_idle) for (auto& r : vector<Rule>(rules)) if (r.on && r.when == L"idle" && ms >= (DWORD)_wtoi(r.arg.c_str()) * 60000) {
            ULONG st = 0;
            CallNtPowerInformation(SystemExecutionState, nullptr, 0, &st, sizeof st);
            if (st & ES_DISPLAY_REQUIRED) break; // a film or a call
            static DWORD said = 0;
            static std::set<wstring> done;
            if (said != li.dwTime) said = li.dwTime, done.clear();
            if (done.insert(key_of(r)).second) happens(L"idle", [&](const wstring& a) { return a == r.arg; });
        }
    }
    if (wanted(L"low") || wanted(L"mains")) {
        SYSTEM_POWER_STATUS p{};
        if (GetSystemPowerStatus(&p) && !(p.BatteryFlag & 128) && p.BatteryLifePercent <= 100) {
            bool plug = p.ACLineStatus == 1;
            static int pct = 101;
            if (bat_known && plug && !was_plug) happens(L"mains");
            if (bat_known && !plug && p.BatteryLifePercent < pct) happens(L"low", [&](const wstring& a) { int n = _wtoi(a.c_str()); return pct > n && p.BatteryLifePercent <= n; });
            was_plug = plug, pct = p.BatteryLifePercent, bat_known = true;
        }
    }
    if (wanted(L"net")) {
        wstring n = radios.online ? radios.net : L"";
        if (!net_known) net_known = radios.online, net_was = n; // where the PC is already is no news
        else if (n != net_was) net_was = n, happens(L"net", [&](const wstring& a) { return !n.empty() && lower(a) == lower(n); });
    }
    if (wanted(L"device")) { // Bluetooth devices that tell their charge, a mouse for example
        vector<wstring> now;
        for (auto& b : bats) if (!(b.icon == 0xE7F8)) now.push_back(b.name);
        if (had_known) for (auto& n : now) if (std::find(had.begin(), had.end(), n) == had.end()) rules_device(n);
        had = now, had_known = true;
    }
    if (wanted(L"open") || wanted(L"close")) look_programs();
}

// ================================================================ the window
static void keep(const vector<Rule>& v) { cfg.set("rules.list", rules_write(v)); }
namespace {
struct RulesWin : WinFrame {
    int at = -2; // the one that is being changed: -1 a new one, -2: the list is shown
    Rule r;
    Edit prog, clock_, net, order, note;
    int what = 0; // 0 something Barq knows or a program, 1 a command, 2 quiet, 3 loud, 4 the look, 5 a note
    RulesWin() : WinFrame(0xE945, T(L"Rules", L"القواعد")) {
        prog.changed = [this] { r.arg = exe_of(prog.t); };
        clock_.changed = [this] { time_put(); };
        net.changed = [this] { r.arg = clean(net.t); };
        order.changed = [this] { r.a = {order.t, L"order:" + trim(order.t)}; };
        note.changed = [this] { r.a = {L"", L"note:" + trim(note.t).substr(0, 120)}; };
    }
    void closed() override { dead = true; if (win == this) win = nullptr; }
    bool key(WPARAM k) override { if (k == VK_ESCAPE && at >= -1) return at = -2, focus = nullptr, scroll = 0, true; return WinFrame::key(k); }
    wstring days() const { size_t c = r.arg.find(L','); return c == wstring::npos ? L"0123456" : r.arg.substr(c + 1); }
    void time_put(const wstring* d = nullptr) {
        int h = -1, m = 0;
        wstring t = clock_.t, dd = d ? *d : days();
        for (auto& c : t) if (c >= 0x660 && c <= 0x669) c = L'0' + (c - 0x660);
        if (swscanf_s(t.c_str(), L"%d:%d", &h, &m) < 1 || h < 0 || h > 23 || m < 0 || m > 59) { r.arg = L"?," + dd; return; }
        r.arg = fmt(L"%02d:%02d,", h, m) + dd;
    }
    void when_put(const wstring& w) {
        if (r.when == w) return;
        r.when = w, r.arg = w == L"low" ? L"20" : w == L"idle" ? L"15" : L"", focus = nullptr;
        if (w == L"open" || w == L"close") r.arg = exe_of(prog.t);
        if (w == L"net") r.arg = clean(net.t);
        if (w == L"time") clock_.t.empty() ? clock_.put(L"22:00") : void(), time_put();
    }
    void begin(int i, const Rule& x) {
        at = i, r = x, scroll = 0, focus = nullptr;
        prog.put(x.when == L"open" || x.when == L"close" ? x.arg : L""), net.put(x.when == L"net" ? x.arg : L""), clock_.put(x.when == L"time" ? x.arg.substr(0, x.arg.find(L',')) : L"");
        auto& t = x.a.target;
        what = begins(t, L"order:") ? 1 : t == L"set:hush1" ? 2 : t == L"set:hush0" ? 3 : begins(t, L"set:look:") ? 4 : begins(t, L"note:") ? 5 : 0;
        order.put(what == 1 ? t.substr(6) : L""), note.put(what == 5 ? t.substr(5) : L"");
    }
    bool good() const { return arg_ok(r.when, r.arg) && do_ok(r.a); }
    float wrap(float y, float x, float w, size_t n, const std::function<wstring(size_t)>& name, const std::function<bool(size_t)>& on, const std::function<void(size_t)>& f, uint64_t seed, const std::function<wchar_t(size_t)>& ic = nullptr) {
        float cx = x;
        for (size_t i = 0; i < n; ++i) {
            wstring t = name(i);
            wchar_t g = ic ? ic(i) : 0;
            bool me = on(i);
            float cw = std::min(260.f, tw(t, 13, 600)) + (g ? 48 : 28);
            if (cx > x && cx + cw > x + w) cx = x, y += 40;
            Rc c{cx, y, cw, 34};
            uint64_t k = id("rc", seed * 100 + i);
            fill(c, 17 * th.radius, me ? th.accent : mix(th.fill, th.fill2, hov(k)));
            Col col = me ? th.on_accent : th.text;
            if (g) glyph(g, {c.x + 11, c.y, 18, c.h}, 13, col);
            text(t, {c.x + (g ? 35 : 14), c.y, cw - (g ? 44 : 24), c.h - 1}, 13, col, LEFT, 600);
            hit(k, c, [f, i](const Ev&) { f(i); });
            cx += cw + 8;
        }
        return y + 44;
    }
    void list(Rc r_) {
        text(T(L"When something happens on the PC, Barq does something for you.", L"لما يصير إشي على الجهاز، برق بيعملك إشي."), {r_.x, r_.y - 4, r_.w - 80, 24}, 13.5f, th.dim);
        toggle(id("ron"), {r_.r() - 48, r_.y - 4, 44, 24}, cfg.b("rules.on", true), [](bool v) { cfg.set("rules.on", v); });
        Rc l{r_.x, r_.y + 34, r_.w, r_.h - 34 - 54};
        size_t from = hits.size();
        clip(l);
        float y0 = l.y - to(id("scroll"), scroll, 24), y = y0;
        bool all = cfg.b("rules.on", true);
        for (size_t i = 0; i < rules.size(); ++i, y += 70) {
            Rc c{l.x, y, l.w - 8, 64};
            if (c.b() < l.y || c.y > l.b()) continue;
            auto& x = rules[i];
            uint64_t k = id("rule", i);
            float a = x.on && all ? 1 : .5f;
            fill(c, 15 * th.radius, mix(th.fill, th.fill2, hov(k) * .7f));
            glyph(when_icon(x.when), {c.x + 14, c.y, 26, c.h}, 17, fade(th.accent, a));
            text(when_words(x), {c.x + 54, c.y + 11, c.w - 210, 22}, 14, fade(th.text, a), LEFT, 650);
            auto z = ran.find(key_of(x));
            text(do_words(x.a) + (z == ran.end() ? L"" : fmt(T(L"   ·   last at %s", L"   ·   آخر مرة %s"), z->second.c_str())), {c.x + 54, c.y + 33, c.w - 210, 20}, 13, fade(th.dim, a));
            hit(k, c, [this, x, i](const Ev&) { begin((int)i, x); }, CLICK, T(L"Click to change it", L"اكبس لتغيّرها"));
            toggle(id("rsw", i), {c.r() - 58, c.cy() - 12, 44, 24}, x.on, [i](bool v) { auto l = rules; if (i < l.size()) l[i].on = v, keep(l); });
            iconbtn(id("rtry", i), {c.r() - 102, c.cy() - 17, 34, 34}, 0xE768, [x] { act(x, true), win_touch(); }, T(L"Try it now", L"جرّبها هسا"), 13);
            iconbtn(id("rdel", i), {c.r() - 140, c.cy() - 17, 34, 34}, 0xE74D, [i] { auto l = rules; if (i < l.size()) l.erase(l.begin() + i), keep(l); }, T(L"Remove", L"إزالة"), 13);
        }
        most = std::max(0.f, y - y0 - l.h), scroll = std::min(scroll, most);
        if (rules.empty()) {
            glyph(0xE945, {l.x, l.y + 24, l.w, 60}, 40, fade(th.dim, .6f));
            text(T(L"There is no rule yet", L"لسا ما في قواعد"), {l.x, l.y + 92, l.w, 28}, 17, th.text, CENTER, 650);
            text(T(L"Begin with one of these, or with your own. Nothing runs before you save it.", L"ابدأ بوحدة من هدول، أو اعمل من عندك. وما بيشتغل إشي قبل ما تحفظ."), {l.x + 30, l.y + 120, l.w - 60, 40}, 13.5f, th.dim, CENTER, 400, TF_WRAP);
            static const Rule ex[] = {{true, L"device", L"", {L"", L"order:volume 30"}}, {true, L"game", L"", {L"", L"set:hush1"}}, {true, L"time", L"23:30,0123456", {L"", L"order:shut down"}}, {true, L"unlock", L"", {L"", L"barq:layout"}}};
            float ey = l.y + 176;
            for (int i = 0; i < 4; ++i, ey += 48) {
                Rc c{l.x + 70, ey, l.w - 140, 42};
                uint64_t k = id("rex", i);
                fill(c, 13 * th.radius, mix(th.fill, th.fill2, hov(k))), glyph(when_icon(ex[i].when), {c.x + 12, c.y, 24, c.h}, 15, th.accent);
                text(when_words(ex[i]) + T(L": ", L": ") + do_words(ex[i].a), {c.x + 46, c.y, c.w - 60, c.h - 1}, 13.5f, th.text, LEFT, 600);
                hit(k, c, [this, x = ex[i]](const Ev&) { begin(-1, x); });
            }
        }
        unclip(), trim_hits(from, l), bar_(l, scroll);
        float by = r_.b() - 42;
        if (rules.size() < MOST) button(id("rnew"), {r_.x, by, 170, 42}, 0xE710, T(L"New rule", L"قاعدة جديدة"), [this] { begin(-1, {true, L"open", L"", {}}); }, true);
        text(T(L"Rest while the PC is locked. Shutting down always waits a minute.", L"بيرتاحوا والجهاز مقفول. والإطفاء دايماً بيستنى دقيقة."), {r_.x + 184, by, r_.w - 184, 42}, 12.5f, th.dim, LEFT, 400, TF_WRAP);
    }
    void edit(Rc r_) {
        Rc s{r_.x, r_.y - 2, r_.w, 58}; // the whole sentence
        fill(s, 15 * th.radius, fade(th.accent, .14f));
        bool aw = arg_ok(r.when, r.arg), dw = do_ok(r.a);
        wstring one = aw ? when_words(r) : wstring(T(L"When...", L"لما...")), two = dw ? do_words(r.a) : wstring(T(L"...what?", L"...شو؟"));
        text(one + (ar ? L"، " : L", ") + two, s.in(18, 0), 16, good() ? th.text : th.dim, LEFT, 650);
        Rc l{r_.x, s.b() + 10, r_.w, r_.h - 58 - 10 - 54};
        size_t from = hits.size();
        clip(l);
        float y0 = l.y - to(id("scroll"), scroll, 24), y = y0, x = l.x, w = l.w - 10;
        auto head_ = [&](const wchar_t* t) { text(t, {x + 2, y, w, 22}, 13, th.accent, LEFT, 700), y += 28; };
        head_(T(L"When", L"لما"));
        y = wrap(y, x, w, std::size(whens), [](size_t i) { return wstring(T(whens[i].en, whens[i].arb)); }, [&](size_t i) { return r.when == whens[i].id; }, [this](size_t i) { when_put(whens[i].id); }, 1, [](size_t i) { return whens[i].icon; });
        y += 4;
        if (r.when == L"open" || r.when == L"close") {
            field(id("rp"), {x, y, w, 42}, prog, T(L"Its file, for example discord.exe", L"اسم ملفه، مثلاً discord.exe"), 0xE74C), y += 50;
            vector<std::pair<wstring, wstring>> o;
            for (auto& q : wins) if (q.path.size() > 3 && q.path[1] == L':') { wstring e = exe_of(q.key); if (std::none_of(o.begin(), o.end(), [&](auto& z) { return z.second == e; }) && o.size() < 10) o.push_back({app_name(q), e}); }
            if (!o.empty()) y = wrap(y, x, w, o.size(), [&](size_t i) { return o[i].first; }, [&](size_t i) { return r.arg == o[i].second; }, [this, o](size_t i) { prog.put(o[i].second), r.arg = o[i].second; }, 2);
        } else if (r.when == L"device") {
            vector<wstring> o{L""};
            for (auto& d : sound.outs) o.push_back(clean(d.second));
            for (auto& b : bats) if (b.icon != 0xE7F8 && std::find(o.begin(), o.end(), clean(b.name)) == o.end()) o.push_back(clean(b.name));
            if (!r.arg.empty() && std::find(o.begin(), o.end(), r.arg) == o.end()) o.push_back(r.arg);
            y = wrap(y, x, w, std::min<size_t>(12, o.size()), [&](size_t i) { return i ? o[i] : wstring(T(L"Any", L"أي واحد")); }, [&](size_t i) { return r.arg == o[i]; }, [this, o](size_t i) { r.arg = o[i]; }, 3);
        } else if (r.when == L"time") {
            field(id("rt"), {x, y, 130, 42}, clock_, L"22:00", 0xE823);
            for (int d = 0; d < 7; ++d) {
                Rc c{x + 142 + d * 62.f, y + 3, 56, 36};
                bool on = days().find((wchar_t)(L'0' + d)) != wstring::npos;
                uint64_t k = id("rday", d);
                fill(c, 11 * th.radius, on ? th.accent : mix(th.fill, th.fill2, hov(k))), text(day_name(d), {c.x, c.y, c.w, c.h - 1}, 12.5f, on ? th.on_accent : th.dim, CENTER, 600);
                hit(k, c, [this, d](const Ev&) { wstring o, n = days(); for (int i = 0; i < 7; ++i) if ((n.find((wchar_t)(L'0' + i)) != wstring::npos) != (i == d)) o += (wchar_t)(L'0' + i); time_put(&o); });
            }
            y += 50;
        } else if (r.when == L"net") {
            field(id("rn"), {x, y, w, 42}, net, T(L"Name of the network", L"اسم الشبكة"), 0xE701), y += 50;
            if (wstring n = clean(radios.net); !n.empty()) y = wrap(y, x, w, 1, [&](size_t) { return n; }, [&](size_t) { return r.arg == n; }, [this, n](size_t) { net.put(n), r.arg = n; }, 4);
        } else if (r.when == L"low" || r.when == L"idle") {
            bool low = r.when == L"low";
            float lo = low ? 5.f : 1.f, hi = low ? 95.f : 120.f, v = (float)_wtoi(r.arg.c_str());
            text(low ? fmt(L"%.0f%%", v) : fmt(T(L"%.0f min", L"%.0f دقيقة"), v), {x, y, 90, 36}, 15, th.text, LEFT, 650);
            slider(id("rs"), {x + 100, y + 15, w - 110, 6}, (v - lo) / (hi - lo), [this, lo, hi, low](float f) { float q = lo + f * (hi - lo); r.arg = fmt(L"%.0f", low ? std::round(q / 5) * 5 : std::max(1.f, std::round(q))); }), y += 44;
        }
        y += 8, head_(T(L"Do", L"اعمل"));
        const wchar_t* kinds[] = {T(L"Something of Barq, a program, a website", L"إشي من برق، برنامج، موقع"), T(L"A command in words", L"أمر بالكلام"), T(L"Barq keeps quiet", L"برق ما يزعجني"), T(L"Barq may speak again", L"برق يرجع يحكي"), T(L"Change the look", L"غيّر الشكل"), T(L"Tell me something", L"احكيلي إشي")};
        const wchar_t ki[] = {0xE945, 0xE8BD, 0xE7ED, 0xEA8F, 0xE790, 0xE70B};
        y = wrap(y, x, w, 6, [&](size_t i) { return wstring(kinds[i]); }, [&](size_t i) { return what == (int)i; }, [this](size_t i) {
            what = (int)i, focus = nullptr;
            r.a = i == 1 ? App{L"", L"order:" + trim(order.t)} : i == 2 ? App{L"", L"set:hush1"} : i == 3 ? App{L"", L"set:hush0"} : i == 4 ? App{L"", L"set:look:" + cfg.s("look.style", L"glass")} : i == 5 ? App{L"", L"note:" + trim(note.t)} : App{};
        }, 5, [&](size_t i) { return ki[i]; });
        y += 4;
        if (what == 0) {
            bool has = !r.a.target.empty();
            Rc c{x, y, w, 46};
            uint64_t k = id("rpick");
            fill(c, 13 * th.radius, mix(th.fill, th.fill2, hov(k)));
            if (has) act_icon(*this, r.a, {c.x + 14, c.y + 11, 24, 24}, th.accent);
            else glyph(0xE710, {c.x + 14, c.y, 24, c.h}, 14, th.accent);
            text(has ? act_name(r.a) : wstring(T(L"Choose what", L"اختار شو")), {c.x + 50, c.y, c.w - 64, c.h - 1}, 14, has ? th.text : th.dim, LEFT, 600);
            hit(k, c, [this](const Ev&) { act_ask(ASK_WHAT, T(L"What should it do?", L"شو يعمل؟"), {}, r.a, [](const Combo&, const App& a) { if (win) win->r.a = a, win->touch(), activate(win->h); }); });
            y += 54;
        } else if (what == 1) {
            field(id("ro"), {x, y, w, 42}, order, T(L"volume 30, mute, dark mode, shut down...", L"الصوت 30، اكتم، غامق، طفي الجهاز..."), 0xE8BD), y += 48;
            wstring q = trim(order.t), n, s_;
            wchar_t ic;
            bool sure, is = order_typed(q, n, s_, ic, sure);
            text(q.empty() ? wstring(T(L"The same words that Start understands", L"نفس الكلام اللي بتفهمه قائمة ابدأ")) : !is ? wstring(T(L"Barq does not understand that yet", L"هاي برق ما فهمها")) : order_power(q) == 4 ? wstring(T(L"Signing out can not be done by a rule", L"تسجيل الخروج ما بيصير بقاعدة")) : order_power(q) >= 0 ? T(L"It asks first and waits a minute: ", L"بيسأل أول وبيستنى دقيقة: ") + n : L"✓  " + n, {x + 4, y, w, 22}, 12.5f, q.empty() ? th.dim : is && order_power(q) != 4 ? th.accent : rgb(0xf5a524), LEFT, 600), y += 28;
        } else if (what == 4) {
            int cur = 0;
            for (int i = 0; i < 4; ++i) if (r.a.target == wstring(L"set:look:") + looks[i].first) cur = i;
            segs(id("rl"), {x, y, 420, 38}, {T(looks[0].second.first, looks[0].second.second), T(looks[1].second.first, looks[1].second.second), T(looks[2].second.first, looks[2].second.second), T(looks[3].second.first, looks[3].second.second)}, cur, [this](int i) { r.a = {L"", wstring(L"set:look:") + looks[i].first}; }), y += 46;
        } else if (what == 5) field(id("rnt"), {x, y, w, 42}, note, T(L"For example: take the charger with you", L"مثلاً: خذ الشاحن معك"), 0xE70B), y += 50;
        most = std::max(0.f, y - y0 - l.h), scroll = std::min(scroll, most);
        unclip(), trim_hits(from, l), bar_(l, scroll);
        float by = r_.b() - 42;
        auto btn = [&](uint64_t k, Rc c, wchar_t ic, const wchar_t* t, bool on, std::function<void()> f, bool main) { if (on) button(k, c, ic, t, std::move(f), main); else fill(c, 10 * th.radius, th.fill), text(t, c, 13, fade(th.dim, .6f), CENTER, 600); };
        btn(id("rsave"), {r_.x, by, 140, 42}, 0xE73E, T(L"Save", L"احفظ"), good(), [this] {
            auto v = rules;
            r.a.name = clean(r.a.name);
            if (at >= 0 && at < (int)v.size()) v[at] = r; else if (v.size() < MOST) v.push_back(r);
            at = -2, scroll = 0, focus = nullptr, keep(v);
        }, true);
        btn(id("rtry2"), {r_.x + 148, by, 160, 42}, 0xE768, T(L"Try it now", L"جرّبها هسا"), dw, [this] { act(r, true); }, false);
        button(id("rback"), {r_.r() - 120, by, 120, 42}, 0, T(L"Cancel", L"إلغاء"), [this] { at = -2, scroll = 0, focus = nullptr; });
    }
    void paint() override { Rc r_ = frame_(); at == -2 ? list(r_) : edit(r_); }
};
}
static void win_touch() { if (win) win->touch(); }
void rules_open() {
    if (!win) win = new RulesWin, win->start(680, 660, T(L"Rules", L"القواعد"));
    apps_scan(), win->show(true), activate(win->h);
}
void rules_rows(Surface& u, Rows& s) {
    s.head(T(L"Rules: when this happens, do that", L"القواعد: لما يصير هيك، اعمل هيك"));
    int on = (int)std::count_if(rules.begin(), rules.end(), [](auto& r) { return r.on; });
    Rc r = s.row(rules.empty() ? wstring(T(L"No rules yet", L"لسا ما في قواعد")) : rules.size() == 1 ? wstring(T(L"One rule", L"قاعدة وحدة")) : fmt(T(L"%d rules, %d of them on", L"%d قواعد، شغّال منهم %d"), (int)rules.size(), on), T(L"A program starts, headphones connect, a time comes: Barq does what you say", L"برنامج يفتح، سماعة تنشبك، ساعة معينة: وبرق بيعمل اللي بتحكيه"), 58, 180, 0xE945);
    u.button(id("rulesopen"), {r.r() - 156, r.cy() - 18, 144, 36}, 0, T(L"Rules", L"القواعد"), [] { rules_open(); }, true);
    if (rules.empty()) return;
    s.sw(T(L"Rules run", L"القواعد شغّالة"), T(L"Off: none of them does anything", L"مطفي: ولا وحدة بتعمل إشي"), "rules.on", true);
    s.sw(T(L"Say it when one of them did something", L"احكيلي لما وحدة تعمل إشي"), L"", "rules.say", true);
}

bool selftest_rules() {
    vector<Rule> v = {{true, L"open", L"discord.exe", {L"الصوت | 30", L"order:volume 30"}}, {false, L"time", L"23:05,0123456", {L"Work", L"barq:mode:work"}}, {true, L"device", L"WH-1000 | XM4", {L"x > y", L"C:\\a b\\c.exe", L"--x=\"1|2\"", L"c:\\a b\\c.exe"}}, {true, L"net", L"بيتنا", {L"", L"note:مرحبا"}}, {true, L"game", L"", {L"", L"set:hush1"}}};
    auto b = rules_read(rules_write(v));
    bool ok = b.size() == 5 && b[0].on && !b[1].on && b[0].arg == L"discord.exe" && b[0].a.target == L"order:volume 30" && b[1].arg == L"23:05,0123456" && b[2].a.args == v[2].a.args && b[2].a.target == v[2].a.target && b[2].arg.find(L'|') == wstring::npos && b[3].arg == L"بيتنا" && b[3].a.target == L"note:مرحبا" && b[4].arg.empty();
    ok &= rules_read(L"rubbish|1>|1>open>|1>open>x>|1>nothing>a>b >barq:shot|1>time>25:00,1>b >barq:shot|1>time>20:00>b >barq:shot|1>low>300>b >barq:shot|1>open>c:\\x.exe>b >barq:shot|1>game>x>b >barq:shot").empty();
    wstring many;
    for (int i = 0; i < 50; ++i) many += L"1>unlock>>b >barq:shot|";
    ok &= rules_read(many).size() == MOST;
    ok &= exe_of(L" C:\\x\\Discord.EXE ") == L"discord.exe" && exe_of(L"discord") == L"discord.exe" && exe_of(L"") == L"" && arg_ok(L"time", L"07:30,5") && !arg_ok(L"time", L"07:30,7") && !arg_ok(L"time", L"07:30,") && arg_ok(L"device", L"") && !arg_ok(L"net", L"");
    // a power action is known as one, also in words, and signing out is not taken
    ok &= power_of({L"", L"barq:sleep"}) == 1 && power_of({L"", L"order:shut down"}) == 3 && power_of({L"", L"order:طفي الجهاز"}) == 3 && power_of({L"", L"order:restart"}) == 2 && power_of({L"", L"order:sleep"}) == 1 && power_of({L"", L"order:volume 30"}) < 0 && power_of({L"", L"barq:shot"}) < 0;
    ok &= !do_ok({L"", L"order:sign out"}) && !do_ok({L"", L"order:make coffee"}) && do_ok({L"", L"order:mute"}) && !do_ok({L"", L"note:"}) && !do_ok({});
    // not too often: two rules that wake each other
    Gate g;
    int n = 0;
    for (int i = 0; i < 600; ++i) n += (g.ask(L"a", 1000 + i * 100) == Gate::GO) + (g.ask(L"b", 1050 + i * 100) == Gate::GO);
    ok &= n == 2 && g.ask(L"a", 61500) == Gate::GO;
    Gate f;
    n = 0;
    for (int i = 0; i < 20; ++i) n += f.ask(fmt(L"%d", i), 1000 + i) == Gate::GO;
    ok &= n == 10 && f.ask(L"new", 200000) == Gate::SHUT && f.ask(L"new", 700000) == Gate::GO;
    // what runs when Barq begins has not just started
    Runs r;
    vector<wstring> c, w;
    r.take({L"a.exe", L"b.exe"}, c, w);
    ok &= c.empty() && w.empty();
    r.take({L"b.exe", L"c.exe"}, c, w);
    ok &= c == vector<wstring>{L"c.exe"} && w == vector<wstring>{L"a.exe"};
    // every sentence can be said in both languages
    bool was = ar;
    for (int l = 0; l < 2; ++l) { ar = l != 0; for (auto& x : v) ok &= !when_words(x).empty() && !do_words(x.a).empty(); for (auto& q : whens) ok &= !when_words({true, q.id, wstring(q.id) == L"time" ? L"08:00,1" : L"5"}).empty(); }
    ar = was;
    return ok;
}
#ifdef BARQ_PROF
void test_rules(int n) { // -1 what has happened, 0 a new one, 1.. change that one, 100 a device, 101 unlocked, 102.. try that one
    if (n == 0) rules_open(), win->begin(-1, {true, L"open", L"", {}});
    else if (n > 0 && n < 100 && n <= (int)rules.size()) rules_open(), win->begin(n - 1, rules[n - 1]);
    else if (n == 100) rules_device(L"Headphones (Test)");
    else if (n == 101) rules_tick(true), rules_tick(false);
    else if (n >= 102 && n - 102 < (int)rules.size()) act(rules[n - 102], true);
    if (n < 0) {
        string o;
        for (auto& r : rules) o += utf8(when_words(r) + L" -> " + do_words(r.a) + L" | " + ran[key_of(r)]) + "\n";
        write_file(data_dir() + L"\\ruled.txt", o + utf8(off_words()));
    }
    win_touch();
}
#endif
