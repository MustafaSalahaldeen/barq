// Good morning: one calm card on the main screen the first time somebody sits down on a day. It is there once,
// goes away with any key, click or by itself, and never comes over a game or a film.
#include "core.h"

static bool pending = false, asked = false; // asked: "barq:morning"
static ULONGLONG pending_at = 0;
static int stamp() { return day_stamp(today()); }
static bool due(int hour_now, int from, int day, int seen) { return hour_now >= from && day != seen; }
static bool due_now() { return cfg.b("morning.on", false) && due(today().wHour, (int)cfg.f("morning.hour", 5), stamp(), _wtoi(cfg.s("morning.day").c_str())); }
static void begin() { if (!demo && due_now()) pending = true, pending_at = GetTickCount64(); }

static const wchar_t* greeting(int h) { return h < 12 ? T(L"Good morning", L"صباح الخير") : h < 17 ? T(L"Good day", L"نهارك سعيد") : T(L"Good evening", L"مسا الخير"); }

namespace {
struct Morning : Surface {
    ULONGLONG at = GetTickCount64();
    bool touched = false; // somebody closed it: it was seen
    vector<std::pair<wstring, wstring>> plan; // sign, what
    wstring zikr, zikr_head;
    double focus = 0;
    Morning() { focusable = true, rtl = ar; }
    void closed() override;
    void away(bool seen) { if (closing) return; if (seen) touched = true, cfg.keep("morning.day", std::to_wstring(stamp())); hide(true); }
    bool key(WPARAM k) override { if (k != VK_SHIFT && k != VK_CONTROL && k != VK_MENU && k != VK_LWIN && GetTickCount64() - at > 350) away(true); return true; }
    void read() {
        SYSTEMTIME t = today();
        plan.clear();
        for (auto& [min, what] : demo ? vector<std::pair<int, wstring>>{{600, T(L"Call the dentist", L"أتصل بالدكتور")}, {1020, T(L"Pick up the cake", L"أجيب الكيكة")}} : remind_list(t.wYear, t.wMonth, t.wDay)) plan.push_back({clock_text(min), what});
        for (auto& s : soon_list()) if (s.days <= 1 || plan.size() < 2) if (s.days <= 30) plan.push_back({s.emo ? s.emo : L"\U0001F4C5", s.name + L"  ·  " + days_text(s.days)});
        if (plan.size() > 4) plan.resize(4);
        zikr = cfg.b("morning.zikr", true) ? zikr_text(zikr_head) : L"";
        focus = demo ? 5400 : focus_of(1);
    }
    Rc card(Rc c, wchar_t ic, const wchar_t* t, Col col) {
        fill(c, 24 * th.radius, fade(rgb(0xffffff), th.light ? .55f : .075f)), stroke(c, 24 * th.radius, fade(th.text, .07f));
        fill({c.x + 18, c.y + 16, 30, 30}, 10 * th.radius, fade(col, .22f)), glyph(ic, {c.x + 18, c.y + 16, 30, 30}, 14, col);
        text(t, {c.x + 58, c.y + 16, c.w - 70, 30}, 13.5f, th.dim, LEFT, 650);
        return {c.x + 22, c.y + 58, c.w - 44, c.h - 72};
    }
    void paint() override {
        SYSTEMTIME t = today();
        int m[6], now = t.wHour * 60 + t.wMinute;
        sun_times(m);
        glass({-40, -40, W() + 80, H() + 80}, 0, .25f);
        Col sun = now < m[1] ? rgb(0xf08a9a) : now < 720 ? rgb(0xffc46b) : now < m[4] ? rgb(0xffd98a) : rgb(0x8f9cff);
        pic({0, 0, W(), H()}, W(), [&](Pic& p) { // the light of this hour, from below
            p.glow(W() * .5f, H() * 1.02f, W() * .62f, fade(sun, th.light ? .34f : .26f)), p.glow(W() * .5f, H() * 1.05f, W() * .30f, fade(sun, .30f));
        });
        float w = std::min(980.f, W() - 60), x = (W() - w) / 2, z = std::min(1.f, (H() - 40) / 760), y = std::max(16.f, H() / 2 - 372 * z);
        text(greeting(t.wHour), {x, y, w, 60}, 42, th.text, CENTER, 700), y += 58 * z;
        text(time_text(), {x, y, w, 118}, 92, th.text, CENTER, 600), y += 122 * z;
        text(date_text(ar ? L"dddd، d MMMM yyyy" : L"dddd, d MMMM yyyy") + L"   ·   " + hijri_text(true), {x, y, w, 30}, 18, th.dim, CENTER, 550), y += 56 * z;
        // weather and prayers
        bool pr = pray_ready(), wt = weather.ok, right_ = pr || wt;
        float gap = 14, hw = (w - gap) / 2;
        if (wt) {
            Rc c = card({x, y, pr ? hw * .8f : w, 172}, 0xE706, weather.city.empty() ? T(L"The weather", L"الجو") : weather.city.c_str(), rgb(th.light ? 0xc98514 : 0xffc46b));
            emoji(weather_emoji(weather.code, weather.day), {c.x, c.y + 4, 66, 66}, 46);
            text(fmt(L"%.0f°", weather.t), {c.x + 82, c.y - 2, 130, 52}, 42, th.text, LEFT, 650), text(weather_text(weather.code), {c.x + 82, c.y + 50, c.w - 84, 24}, 14.5f, th.dim, LEFT, 550);
            if (!weather.days.empty()) text(fmt(T(L"Up to %.0f°, down to %.0f°", L"العظمى %.0f°، والصغرى %.0f°"), weather.days[0].hi, weather.days[0].lo), {c.x, c.y + 78, c.w, 24}, 13.5f, th.dim, LEFT, 500);
        }
        if (pr) {
            float px_ = wt ? x + hw * .8f + gap : x;
            PrayNow p = pray_now();
            Rc c = card({px_, y, x + w - px_, 172}, 0xEC92, T(L"Prayer times", L"مواقيت الصلاة"), rgb(th.light ? 0x1f8a6b : 0x6fdcb4));
            text(wstring(pray_name(p.next)) + L"  ·  " + left_text(p.left), {c.x + 130, c.y - 42, c.w - 130, 30}, 14, th.text, RIGHT, 650);
            float cw = c.w / 6;
            for (int i = 0; i < 6; ++i) {
                Rc q{c.x + i * cw, c.y + 8, cw, 78};
                bool on = i == p.next % 6, gone = p.m[i] < now && !on;
                if (on) fill(q.in(2, 0), 16 * th.radius, th.accent);
                Col k = on ? th.on_accent : gone ? fade(th.dim, .75f) : th.text;
                text(pray_name(i), {q.x, q.y + 12, q.w, 24}, 13, on ? th.on_accent : th.dim, CENTER, 600), text(clock_text(p.m[i]), {q.x, q.y + 38, q.w, 26}, 15.5f, k, CENTER, 700);
            }
        }
        if (right_) y += 172 + gap;
        // today, and yesterday
        bool f = focus >= 60;
        Rc c = card({x, y, f ? w * .64f : w, 158}, 0xE787, T(L"Today", L"اليوم"), th.accent);
        if (plan.empty()) text(T(L"Nothing planned. The day is yours.", L"ما في إشي مخطط. اليوم إلك."), {c.x, c.y - 2, c.w, 40}, 17, th.text, LEFT, 550);
        size_t rows = std::min<size_t>(plan.size(), 4);
        float cw = rows > 2 ? c.w / 2 - 6 : c.w;
        for (size_t i = 0; i < rows; ++i) {
            float rx = c.x + (i / 2) * (cw + 12), ry = c.y - 2 + (i % 2) * 40;
            bool clock = !plan[i].first.empty() && plan[i].first[0] < 0x700 && plan[i].first[0] >= L'0' && plan[i].first[0] <= L'9';
            float lw = clock ? std::max(48.f, tw(plan[i].first, 14, 700) + 14) : 34;
            if (clock) text(plan[i].first, {rx, ry, lw, 34}, 14, th.accent, LEFT, 700); else emoji(plan[i].first.c_str(), {rx - 2, ry, 28, 34}, 16);
            text(plan[i].second, {rx + lw, ry, cw - lw, 34}, 15, th.text, LEFT, 550);
        }
        if (f) {
            Rc e = card({x + w * .64f + gap, y, w * .36f - gap, 158}, 0xE823, T(L"Focus yesterday", L"تركيز مبارح"), rgb(th.light ? 0x7a5ae0 : 0xb7a2ff));
            text(span_text((int)focus - 59), {e.x, e.y - 6, e.w, 46}, 30, th.text, LEFT, 700), text(T(L"Well done", L"يعطيك العافية"), {e.x, e.y + 40, e.w, 24}, 14, th.dim, LEFT, 550);
        }
        y += 158 + 18;
        if (!zikr.empty()) text(zikr, {x + 40, y, w - 80, 62}, 19, th.text, CENTER, 550, TF_WRAP), y += 66;
        // the way out
        float by = std::min(H() - 62, y + 10), bw = std::max(130.f, tw(T(L"Not today", L"مش اليوم"), 13.5f, 600) + 44);
        button(id("start"), {W() / 2 - bw - 6, by, bw, 40}, 0, T(L"Let's begin", L"يلا نبدأ"), [this] { away(true); }, true);
        button(id("no"), {W() / 2 + 6, by, bw, 40}, 0, T(L"Not today", L"مش اليوم"), [this] { away(true); });
    }
    LRESULT message(UINT m_, WPARAM, LPARAM, bool&) override { // a click beside everything
        if ((m_ == WM_LBUTTONUP && !hot) || m_ == WM_RBUTTONDOWN) if (GetTickCount64() - at > 350) away(true);
        return 0;
    }
};
}
static Morning* there = nullptr;
void Morning::closed() { dead = true; if (there == this) there = nullptr; }
static void show_() {
    if (there) return;
    auto ms = screens_all();
    if (ms.empty()) return;
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(ms[0], &mi);
    auto& r = mi.rcMonitor;
    there = new Morning, there->mon = ms[0], there->s = dpi_of(ms[0]), there->read();
    there->create(true), there->place(r.left, r.top, r.right - r.left, r.bottom - r.top);
    there->show(true), activate(there->h);
}
void morning_open(bool by_hand) { asked = by_hand, pending = false, show_(); }
void morning_init() { begin(); }
void morning_tick(bool locked) {
    static bool was = false;
    static DWORD idle_was = 0;
    if (locked) { was = true, pending = false; if (there) there->away(false); return; }
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    DWORD idle = GetTickCount() - li.dwTime;
    if (was || (idle_was > 5400000 && idle < 3000)) begin(); // unlocked, or back after a night without a lock
    was = false, idle_was = idle;
    if (there) {
        static int minute = -1;
        if (int m = today().wMinute; m != minute) minute = m, there->touch();
        if (GetTickCount64() - there->at > (ULONGLONG)cfg.f("morning.secs", 40) * 1000) there->away(asked); // nobody was there: once more at the next unlock
        return;
    }
    if (!pending) return;
    if (GetTickCount64() - pending_at > 600000) { pending = false; return; } // the moment is over
    if (GetTickCount64() - pending_at < 2500 || (!weather.ok && GetTickCount64() - pending_at < 9000) || !good_moment() || !due_now()) return;
    asked = false, pending = false, show_();
}
void morning_rows(Surface& u, Rows& s) {
    s.head(T(L"Good morning", L"صباح الخير"));
    s.sw(T(L"A calm card at the start of the day", L"بطاقة هادية ببداية اليوم"), T(L"The first time you unlock the PC. Never over a game or full screen.", L"أول مرة تفتح الجهاز باليوم. وأبداً مش فوق لعبة أو ملء الشاشة."), "morning.on", false);
    if (cfg.b("morning.on", false)) {
        s.num(T(L"Not before", L"مش قبل الساعة"), L"", "morning.hour", 0, 14, 5, L"%.0f:00", 1);
        s.num(T(L"Closes by itself after", L"بتسكّر لحالها بعد"), T(L"Seconds", L"ثواني"), "morning.secs", 15, 120, 40, L"%.0f", 5);
        s.sw(T(L"With a short dhikr", L"مع ذكر قصير"), L"", "morning.zikr", true);
    }
    u.button(id("mopen"), {s.x, s.y, 220, 38}, 0xE706, T(L"Show it now", L"ورجيني ياها"), [] { ui([] { morning_open(true); }); }), s.y += 48;
}
bool selftest_morning() {
    bool ok = !due(4, 5, 20270101, 20261231) && due(5, 5, 20270101, 20261231) && due(23, 5, 20270101, 0) && !due(9, 5, 20270101, 20270101) && due(0, 0, 20270102, 20270101);
    return ok && wcscmp(greeting(0), greeting(13)) && wcscmp(greeting(13), greeting(17));
}
