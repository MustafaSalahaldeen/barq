// The day of a Muslim beside the prayer times: Ramadan, and the adhkar of the morning and the evening.
#include "core.h"

static int key_of(const SYSTEMTIME& t) { return t.wYear * 10000 + t.wMonth * 100 + t.wDay; }
static int sec_now() { SYSTEMTIME t = today(); return t.wHour * 3600 + t.wMinute * 60 + t.wSecond; }

// ================================================================ Ramadan
static bool fasting(int add) { // today or tomorrow
    wstring m = cfg.s("ramadan.mode", L"auto");
    if (m == L"off" || !pray_ready()) return false;
    if (m == L"on") return true;
    if (!cfg.b("pray.on", pray_home())) return false;
    static int day = 0;
    static float shift = 0;
    static bool is[2]{};
    SYSTEMTIME t = today();
    if (int k = key_of(t); k != day || shift != cfg.f("hijri.shift", 0)) day = k, shift = cfg.f("hijri.shift", 0), is[0] = hijri_of(t).m == 9, is[1] = hijri_of(day_plus(t, 1)).m == 9;
    return is[add];
}
static Fast fast_at(int sec, int fajr, int maghrib, int imsak, bool today_, bool tomorrow) {
    int im = (fajr - imsak) * 60, f = fajr * 60, m = maghrib * 60;
    Fast o;
    if (sec >= m) { if (tomorrow) o = {FAST_SUHOOR, im / 60, 86400 - sec + im, (float)(sec - m) / (86400 - m + im)}; }
    else if (!today_) return o;
    else if (sec < im) o = {FAST_SUHOOR, im / 60, im - sec, (float)(sec + 86400 - m) / (86400 - m + im)};
    else if (sec < f) o = {FAST_IMSAK, f / 60, f - sec, 1};
    else o = {FAST_IFTAR, maghrib, m - sec, (float)(sec - f) / (m - f)};
    return o;
}
Fast fast_now() {
    bool a = fasting(0), b = fasting(1);
    if (!a && !b) return {};
    PrayNow p = pray_now(); // in the evening until Isha this is still the Fajr of today, a minute off at most
    return fast_at(sec_now(), p.m[0], p.m[4], (int)cfg.f("ramadan.imsak", 10), a, b);
}
wstring fast_words(const Fast& f) {
    wstring left = f.left < 600 ? mmss(f.left) : span_text(f.left);
    if (f.what == FAST_IMSAK) return T(L"Imsak, Fajr in ", L"إمساك، الفجر بعد ") + left;
    return (f.what == FAST_IFTAR ? T(L"Iftar in ", L"الإفطار بعد ") : T(L"Suhoor ends in ", L"الإمساك بعد ")) + left;
}
bool fast_watch(Fast& f) { // the island counts
    wstring how = cfg.s("ramadan.isl", L"all");
    if (demo || how == L"off") return false;
    f = fast_now();
    return f.what == FAST_IMSAK || (f.what && f.left < (how == L"near" ? 3600 : f.what == FAST_IFTAR ? 86400 : 3 * 3600));
}
void fast_row(Surface& u, Rc c) { // in the home panel
    Fast f = fast_now();
    u.fill(c, 13 * th.radius, th.fill);
    u.emoji(f.what == FAST_IFTAR ? L"\U0001F319" : L"\U0001F963", {c.x + 8, c.y, 30, c.h}, 16);
    u.text(fast_words(f), {c.x + 44, c.y, c.w * .56f, c.h - 1}, 13, th.text, LEFT, 650);
    float w = 0;
    if (f.what) {
        wstring t = clock_text(f.at);
        w = u.tw(t, 13, 650) + 4;
        u.text(t, {c.r() - 14 - w, c.y, w, c.h - 1}, 13, th.accent, RIGHT, 650);
    }
    Rc b{c.x + 44 + c.w * .56f, c.cy() - 2.5f, c.w * .44f - 70 - w, 5};
    if (b.w > 20) u.fill(b, 3, th.fill2), u.fill({b.x, b.y, std::max(5.f, b.w * std::clamp(f.part, 0.f, 1.f)), b.h}, 3, th.accent);
}
bool iftar_now() { return fasting(0); } // Maghrib is more than a prayer today
static void ramadan_tick() {
    static int day = 0;
    static bool said[2]{};
    bool a = fasting(0), b = fasting(1);
    if (!a && !b) return;
    SYSTEMTIME t = today();
    if (int k = key_of(t); k != day) day = k, said[0] = said[1] = false;
    PrayNow p = pray_now();
    int s = sec_now(), im = (int)cfg.f("ramadan.imsak", 10), at = (p.m[0] - im) * 60, ta = (int)cfg.f("ramadan.tarawih", 20), at2 = std::min(p.m[5] + ta, 1438) * 60;
    auto say = [&](const wchar_t* e, const wstring& x, const wstring& y) {
        note_say({e, 0, x, y, {0, 0, 0, 0}, cfg.b("mode.pray", true)}, 15000, true);
        if (cfg.b("pray.game", true)) banner_show(e, x, y, 9000, false);
    };
    if (a && !said[0] && s >= at && s < at + 60 && s < 43200 && cfg.b("ramadan.say", true)) said[0] = true, say(L"\U0001F319", T(L"Time for imsak", L"حان وقت الإمساك"), T(L"Fajr at ", L"الفجر ") + clock_text(p.m[0]));
    if (b && !said[1] && ta > 0 && s >= at2 && s < at2 + 60) said[1] = true, say(L"\U0001F54C", T(L"Time for tarawih", L"حان وقت التراويح"), T(L"May it be accepted", L"تقبّل الله"));
}

// ================================================================ adhkar
// Only short ones that everybody knows. Of the Quran only the name of the verses is written here, not the words.
struct Zikr { int part, n; const wchar_t* t; }; // part 1: morning, 2: evening, 3: both; n: how often
static const Zikr all_zikr[] = {
    {3, 1, L"آية الكرسي"},
    {3, 3, L"سورة الإخلاص، وسورة الفلق، وسورة الناس"},
    {1, 1, L"أصبحنا وأصبح الملك لله، والحمد لله، لا إله إلا الله وحده لا شريك له، له الملك وله الحمد، وهو على كل شيء قدير"},
    {2, 1, L"أمسينا وأمسى الملك لله، والحمد لله، لا إله إلا الله وحده لا شريك له، له الملك وله الحمد، وهو على كل شيء قدير"},
    {1, 1, L"اللهم بك أصبحنا، وبك أمسينا، وبك نحيا، وبك نموت، وإليك النشور"},
    {2, 1, L"اللهم بك أمسينا، وبك أصبحنا، وبك نحيا، وبك نموت، وإليك المصير"},
    {3, 1, L"اللهم أنت ربي لا إله إلا أنت، خلقتني وأنا عبدك، وأنا على عهدك ووعدك ما استطعت، أعوذ بك من شر ما صنعت، أبوء لك بنعمتك عليّ، وأبوء بذنبي، فاغفر لي فإنه لا يغفر الذنوب إلا أنت"},
    {3, 3, L"بسم الله الذي لا يضر مع اسمه شيء في الأرض ولا في السماء، وهو السميع العليم"},
    {3, 3, L"رضيت بالله ربًّا، وبالإسلام دينًا، وبمحمد ﷺ نبيًّا"},
    {2, 3, L"أعوذ بكلمات الله التامات من شر ما خلق"},
    {3, 7, L"حسبي الله لا إله إلا هو، عليه توكلت، وهو رب العرش العظيم"},
    {3, 1, L"يا حي يا قيوم برحمتك أستغيث، أصلح لي شأني كله، ولا تكلني إلى نفسي طرفة عين"},
    {1, 3, L"سبحان الله وبحمده، عدد خلقه، ورضا نفسه، وزنة عرشه، ومداد كلماته"},
    {3, 100, L"سبحان الله وبحمده"},
};
static vector<Zikr> zikr_of(int part) { vector<Zikr> v; for (auto& z : all_zikr) if (z.part & part) v.push_back(z); return v; }
static int adhkar_part(int min, const int m[6], int am, int pm) { // whose time it is, 0: none
    if (min >= m[0] + am && min < m[2]) return 1;
    return min >= m[3] + pm && min < m[5] ? 2 : 0;
}
struct Place_ { int i = 0, n = 0; bool done = false; };
static bool zikr_step(Place_& p, const vector<Zikr>& v) { // one more; true: that was the last of all
    if (++p.n < v[p.i].n) return false;
    p.n = 0;
    if (++p.i < (int)v.size()) return false;
    return p.i = (int)v.size() - 1, p.done = true;
}
static const char* place_key[] = {"", "adhkar.am.at", "adhkar.pm.at"}; // "20270104:3:1:0", so that a restart goes on where it was
static Place_ place_now(int part) {
    int d = 0, i = 0, n = 0, done = 0;
    if (swscanf_s(cfg.s(place_key[part]).c_str(), L"%d:%d:%d:%d", &d, &i, &n, &done) != 4 || d != key_of(today())) return {};
    int most = (int)zikr_of(part).size() - 1;
    return {std::clamp(i, 0, most), std::max(0, n), done != 0};
}
static void place_keep(int part, const Place_& p) { cfg.keep(place_key[part], fmt(L"%d:%d:%d:%d", key_of(today()), p.i, p.n, p.done)); }

struct Adhkar : Surface {
    static constexpr float WW = 400, HH = 304, M = 14;
    int part = 1;
    Place_ at;
    vector<Zikr> v;
    POINT grab{};
    bool moved = false;
    void go(int by) { at.i = std::clamp(at.i + by, 0, (int)v.size() - 1), at.n = 0, set_to(id("in"), 0), place_keep(part, at); }
    void count() {
        if (at.done) return;
        int was = at.i;
        zikr_step(at, v), place_keep(part, at);
        if (was != at.i) set_to(id("in"), 0);
        if (at.done) SetTimer(host, 112, 2600, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), adhkar_close(); });
    }
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 24 * th.radius, M, .12f), glass(r, 24 * th.radius, .35f);
        hit(id("zk"), r, [this](const Ev& e) {
            if (e.kind == DOWN) GetCursorPos(&grab), grab.x -= px, grab.y -= py, moved = false;
            else if (e.kind == DRAG) {
                POINT p;
                GetCursorPos(&p);
                if (!moved && std::abs(p.x - grab.x - px) + std::abs(p.y - grab.y - py) < 6) return;
                moved = true, place(p.x - grab.x, p.y - grab.y, pw, ph);
            } else if (e.kind == UP) { if (moved) cfg.keep("adhkar.pos", fmt(L"%d:%d", px, py)); }
            else if (e.kind == CLICK && !moved) count();
        }, CLICK | DOWN | DRAG | UP);
        text(part == 1 ? L"أذكار الصباح" : L"أذكار المساء", {r.x + 22, r.y + 14, 160, 24}, 14, th.accent, LEFT, 700);
        iconbtn(id("zx"), {r.r() - 42, r.y + 11, 30, 30}, 0xE711, [this] { at.done = true, place_keep(part, at), adhkar_close(); }, T(L"Not today", L"مش اليوم"), 11);
        iconbtn(id("zl"), {r.r() - 76, r.y + 11, 30, 30}, 0xE823, [] { adhkar_later(); }, T(L"In half an hour", L"بعد نص ساعة"), 13);
        if (at.done) {
            emoji(L"\U0001F932", {r.x, r.y + 76, r.w, 60}, 40);
            text(L"تقبّل الله", {r.x, r.y + 146, r.w, 36}, 22, th.text, CENTER, 650);
            return;
        }
        text(fmt(L"%d من %d", at.i + 1, (int)v.size()), {r.r() - 190, r.y + 14, 106, 24}, 12.5f, th.dim, RIGHT, 600);
        const Zikr& z = v[at.i];
        wstring t = z.t;
        float a = std::clamp(to(id("in"), 1, 14), 0.f, 1.f), size = t.size() > 150 ? 16.f : t.size() > 60 ? 18.5f : 23.f;
        if (z.t == all_zikr[0].t || z.t == all_zikr[1].t) text(L"اقرأ", {r.x, r.y + 58, r.w, 24}, 14, fade(th.dim, a), CENTER, 600);
        text(t, {r.x + 24, r.y + 46, r.w - 48, 138}, size, fade(th.text, a), CENTER, 600, TF_WRAP);
        // the counter: the whole card is the button
        float cy = r.b() - 48;
        ring(r.cx(), cy, 27, 5, to(id("n"), (float)at.n / z.n, 26), th.accent, th.fill2);
        text(z.n == 1 ? L"✓" : fmt(L"%d", z.n - at.n), {r.cx() - 27, cy - 17, 54, 33}, z.n > 99 ? 15.f : 18.f, th.text, CENTER, 700);
        text(z.n == 1 ? L"مرة واحدة" : z.n > 10 ? fmt(L"%d مرة", z.n) : fmt(L"%d مرات", z.n), {r.x + 22, cy - 12, 96, 24}, 12.5f, th.dim);
        iconbtn(id("zp"), {r.r() - 88, cy - 16, 32, 32}, 0xE76C, [this] { go(-1); }, T(L"The one before", L"اللي قبله"), 12);
        iconbtn(id("zn"), {r.r() - 52, cy - 16, 32, 32}, 0xE76B, [this] { if (at.i + 1 < (int)v.size()) go(1); else at.n = v[at.i].n - 1, count(); }, T(L"The next one", L"اللي بعده"), 12);
        for (int i = 0; i < (int)v.size(); ++i) { // how far it is
            float w = (r.w - 44) / v.size();
            fill({r.x + 22 + i * w, r.b() - 10, w - 3, 3}, 1.5f, i < at.i ? th.accent : i == at.i ? fade(th.accent, .5f) : th.fill2);
        }
    }
    void closed() override { if (gone) dead = true; }
    bool gone = false;
};
static Adhkar* card = nullptr;
static ULONGLONG later = 0;
static bool by_hand = false;
static void card_make(int part) {
    if (!card) card = new Adhkar, card->rtl = true, card->create(true);
    card->part = part, card->v = zikr_of(part), card->at = place_now(part);
    HMONITOR m = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    float s = dpi_of(m);
    int w = (int)(Adhkar::WW * s), h = (int)(Adhkar::HH * s), x = mi.rcWork.right - w - 8, y = mi.rcWork.bottom - h - 8;
    if (int a, b; swscanf_s(cfg.s("adhkar.pos").c_str(), L"%d:%d", &a, &b) == 2) {
        POINT p{a + w / 2, b + h / 2};
        if (HMONITOR k = MonitorFromPoint(p, MONITOR_DEFAULTTONULL)) x = a, y = b, m = k, GetMonitorInfoW(m, &mi), s = dpi_of(m), w = (int)(Adhkar::WW * s), h = (int)(Adhkar::HH * s);
    }
    card->mon = m, card->s = s, card->place(x, y, w, h);
    card->show(true);
}
void adhkar_close() {
    by_hand = false;
    if (card) card->gone = true, card->shown ? card->hide(true) : card->closed(), card = nullptr;
}
void adhkar_later() { later = GetTickCount64() + 1800000, adhkar_close(); }
void adhkar_open() { // by hand: also outside its time, and once more
    int m[6];
    sun_times(m);
    int part = sec_now() / 60 >= m[3] || sec_now() / 60 < m[0] ? 2 : 1;
    if (place_now(part).done) place_keep(part, {});
    by_hand = true, later = 0, card_make(part);
}
static void adhkar_tick(bool busy) {
    bool on = cfg.b("adhkar.on", false);
    if (!on && !card) return;
    int m[6], part = 0;
    sun_times(m);
    if (on && GetTickCount64() >= later) part = adhkar_part(sec_now() / 60, m, (int)cfg.f("adhkar.am.after", 20), (int)cfg.f("adhkar.pm.after", 20));
    if (part && !cfg.b(part == 1 ? "adhkar.am" : "adhkar.pm", true)) part = 0;
    if (card && !by_hand && part != card->part) return adhkar_close(); // its time is over
    if (!card && (!part || place_now(part).done)) return;
    busy |= calm_on || full_screen(card ? card->mon : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    if (busy) { if (card && card->shown && !card->closing) card->hide(); } // it comes back afterwards
    else if (!card) card_make(part);
    else if (!card->shown) card->show(true);
}

// ================================================================
bool day_go(const wstring& what) { // from Start
    if (what == L"barq:reminders") remind_open(L"");
    else if (what == L"barq:adhkar") adhkar_open();
    else if (what.rfind(L"barq:remind:", 0) == 0) remind_start(what.substr(12));
    else return false;
    return true;
}
void day_tick(bool locked) {
    if (demo) return;
    bool busy = locked || play.on;
    ramadan_tick(), adhkar_tick(busy), remind_tick(busy), night_tick();
}
Surface* demo_adhkar(int x, int y) {
    auto* c = new Adhkar;
    c->rtl = true, c->v = zikr_of(1), c->at = {5, 1}, c->create(true), c->place(x, y, (int)Adhkar::WW, (int)Adhkar::HH);
    return c;
}
bool selftest_day() {
    // Fajr 5:00, Maghrib 18:00, imsak ten minutes before
    auto f = [](int min, bool a, bool b) { return fast_at(min * 60, 300, 1080, 10, a, b); };
    Fast x = f(600, true, true), y = f(120, true, true), z = f(295, true, true), n = f(1200, true, true);
    bool ok = x.what == FAST_IFTAR && x.left == 480 * 60 && x.at == 1080 && y.what == FAST_SUHOOR && y.left == 170 * 60 && y.at == 290 && z.what == FAST_IMSAK && z.left == 300 && n.what == FAST_SUHOOR && n.left == (1440 - 1200 + 290) * 60;
    ok &= !f(600, false, true).what && f(1200, false, true).what == FAST_SUHOOR && !f(1200, true, false).what && f(1079, true, false).what == FAST_IFTAR; // the evening before the first day, and the last one
    for (int i = 0; i < 1440; ++i) { Fast q = f(i, true, true); ok &= q.what && q.left > 0 && q.part >= 0 && q.part <= 1; }
    const int m[6] = {300, 390, 720, 930, 1080, 1170};
    ok &= !adhkar_part(310, m, 20, 20) && adhkar_part(320, m, 20, 20) == 1 && adhkar_part(719, m, 20, 20) == 1 && !adhkar_part(720, m, 20, 20) && !adhkar_part(940, m, 20, 20) && adhkar_part(950, m, 20, 20) == 2 && !adhkar_part(1170, m, 20, 20) && !adhkar_part(60, m, 20, 20);
    for (int part : {1, 2}) {
        auto v = zikr_of(part);
        int all = 0, clicks = 0;
        for (auto& q : v) all += q.n;
        Place_ p;
        while (clicks < 999 && !p.done) zikr_step(p, v), ++clicks;
        ok &= p.done && clicks == all && v.size() == (part == 1 ? 11 : 11);
    }
    return ok;
}
