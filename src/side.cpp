// A screen that has nothing to do becomes a board: a large clock, the prayers, the weather, what is playing, what is to
// be done. As soon as a window opens there it is gone, and comes back when the screen is empty again.
// Every part is a window of its own, so that a new minute paints the clock and not the whole screen.
#include "core.h"

namespace {
enum { CLOCK, PRAY, SONG, SKY, TODO, PARTS };
struct Part { const char* key; const wchar_t *en, *arb; float w, h, share; }; // so large it is drawn, and how much of the height it wants
const Part parts[] = {
    {"side.clock", L"Clock and date", L"الساعة والتاريخ", 520, 230, 2.1f}, {"side.pray", L"Prayer times", L"أوقات الصلاة", 520, 190, 1.35f}, {"side.song", L"What is playing", L"اللي شغّال", 420, 130, 1.f},
    {"side.sky", L"Weather", L"الجو", 420, 200, 1.4f}, {"side.todo", L"To do", L"المهام", 380, 220, 1.7f},
};
struct Spot { int part; RECT r; };
struct Sheet : Surface { // behind all of it
    Sheet() { stays = lays_itself = true; }
    void closed() override { dead = true; }
    LRESULT message(UINT m, WPARAM, LPARAM l, bool& done) override {
        if (m == WM_WINDOWPOSCHANGING) { auto* p = (WINDOWPOS*)l; if (!(p->flags & SWP_NOZORDER)) p->hwndInsertAfter = HWND_BOTTOM; done = true; }
        return 0;
    }
    void paint() override;
};
struct Tile : Surface {
    int part = 0;
    bool set = false; // it has its place above the sheet
    Edit note;
    Tile() { stays = true; }
    void closed() override { dead = true; }
    LRESULT message(UINT m, WPARAM, LPARAM l, bool& done) override {
        if (m == WM_WINDOWPOSCHANGING) { if (set) ((WINDOWPOS*)l)->flags |= SWP_NOZORDER; done = true; } // the keyboard does not lift it over other windows
        if (m == WM_KILLFOCUS && focus) focus = nullptr, touch();
        return 0;
    }
    void paint() override;
};
struct Board { HMONITOR m = nullptr; RECT r{}; Sheet* back = nullptr; vector<Tile*> v; ULONGLONG free_since = 0; bool away = false; };
}
static vector<Board> boards;

static vector<Spot> lay(const RECT& r, float s, const vector<int>& want, bool rtl) { // the parts on a screen, wide or upright
    vector<Spot> o;
    float w = (r.right - r.left) / s, h = (r.bottom - r.top) / s, top = std::min(64.f, h * .08f), foot = std::min(104.f, h * .11f), side_ = std::max(18.f, w * .035f), gap = 18;
    vector<vector<int>> cols(1);
    if (w > h * 1.1f && want.size() > 1) {
        cols.resize(2);
        for (int p : want) cols[p > SONG].push_back(p);
        if (cols[0].empty() || cols[1].empty()) { // one side only: half of them move over
            auto& a = cols[0].empty() ? cols[1] : cols[0];
            auto& b = cols[0].empty() ? cols[0] : cols[1];
            while (a.size() > b.size() + 1) b.insert(b.begin(), a.back()), a.pop_back();
            if (b.empty()) cols = {a};
        }
    } else cols[0] = want;
    float all = w - 2 * side_, x = side_;
    for (size_t c = 0; c < cols.size(); ++c) {
        float cw = cols.size() == 1 ? all : c ? all - (all - gap) * .56f - gap : (all - gap) * .56f, sum = 0, y = top;
        for (int p : cols[c]) sum += parts[p].share;
        float room = h - top - foot - gap * (cols[c].size() - 1.f);
        for (int p : cols[c]) {
            float ph = room * parts[p].share / sum, px = rtl ? w - x - cw : x;
            o.push_back({p, {r.left + (LONG)(px * s), r.top + (LONG)(y * s), r.left + (LONG)((px + cw) * s), r.top + (LONG)((y + ph) * s)}});
            y += ph + gap;
        }
        x += cw + gap;
    }
    return o;
}
static void menu(HMONITOR m, POINT p) {
    int c = popup(host, p, {{1, T(L"Hide it for now", L"اخفيها هسا")}, {2, T(L"Settings of the board", L"إعدادات اللوحة")}});
    if (c == 1) { for (auto& b : boards) if (b.m == m) b.away = true; side_windows(); }
    if (c == 2) settings_open(L"cards");
}
void Sheet::paint() {
    wstring b = cfg.s("side.back", L"glass");
    if (b == L"black" || oled_black(mon)) fill({0, 0, W(), H()}, 0, rgb(0));
    else if (b != L"none") glass({-40, -40, W() + 80, H() + 80}, 0), fill({0, 0, W(), H()}, 0, th.light ? rgb(0xffffff, .10f) : rgb(0, .20f));
    else fill({0, 0, W(), H()}, 0, rgb(0, .004f)); // the wallpaper stays; it is there for the mouse
    hit(id("sheet"), {0, 0, W(), H()}, [this](const Ev& e) { if (e.kind == RCLICK) menu(mon, e.screen); }, RCLICK);
}
void Tile::paint() {
    Rc r{4, 4, W() - 8, H() - 8};
    if (part != CLOCK) glass(r, 26 * th.radius);
    hit(id("tile"), {0, 0, W(), H()}, [this](const Ev& e) { if (e.kind == RCLICK) menu(mon, e.screen); }, RCLICK);
    if (part == CLOCK) { // on the sheet itself, without a frame
        bool white = !th.light || cfg.s("side.back", L"glass") != L"glass" || oled_black(mon);
        Col c = white ? rgb(0xffffff, .97f) : th.text, d = white ? rgb(0xffffff, .72f) : th.dim;
        wstring t = time_text(), date = date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM") + (hijri_on() ? L"  ·  " + hijri_text(false) : L"");
        float size = 150, one = tw(t, 100, 600), dz = 24;
        size = std::min({(r.h - 50) / 1.18f, one > 0 ? (r.w - 20) / one * 100 : size, 260.f});
        if (float x = tw(date, dz, 500); x > r.w - 20) dz *= (r.w - 20) / x;
        float h = size * 1.12f + 44, y = r.cy() - h / 2;
        text(t, {r.x, y, r.w, size * 1.12f}, size, c, CENTER, 600), text(date, {r.x, y + size * 1.12f + 4, r.w, 36}, dz, d, CENTER, 500);
    } else if (part == PRAY) {
        if (!pray_ready()) { text(T(L"Choose your town, then the prayer times are here", L"اختار مدينتك وبتطلع أوقات الصلاة هون"), r, 15, th.dim, CENTER); hit(id("town"), r, [](const Ev&) { settings_open(L"pray"); }); return; }
        PrayNow p = pray_now();
        int on = p.stage ? p.cur : p.next;
        float x = r.x + 24, w = r.w - 48, y = r.cy() - 82;
        text(pray_name(on, p.stage || on), {x, y, w * .5f, 40}, 28, th.text, LEFT, 650), text(clock_text(p.m[on]), {x + w * .5f, y, w * .5f, 40}, 28, th.text, RIGHT, 600);
        text(p.stage == 1 ? T(L"Time for the call", L"حان وقت الأذان") : p.stage == 3 ? T(L"The prayer begins", L"حان وقت الإقامة") : T(L"The next prayer", L"الصلاة الجاية"), {x, y + 40, w * .5f, 22}, 14, th.dim);
        text(pray_words(p), {x + w * .4f, y + 40, w * .6f, 22}, 14, th.accent, RIGHT, 600);
        Rc b{x, y + 70, w, 5};
        fill(b, 3, th.fill2), fill({b.x, b.y, std::max(5.f, b.w * (p.stage ? p.done : p.part)), b.h}, 3, th.accent);
        float cw = w / 6;
        for (int i = 0; i < 6; ++i) {
            Rc c{x + i * cw, y + 88, cw, 74};
            bool it = i == on;
            if (it) fill(c.in(3, 0), 15 * th.radius, th.accent);
            text(pray_name(i), {c.x, c.y + 12, c.w, 22}, 14, it ? th.on_accent : th.dim, CENTER, 500), text(clock_text(p.m[i]), {c.x, c.y + 36, c.w, 24}, tw(clock_text(p.m[i]), 17, 650) > cw - 8 ? 13.f : 17.f, it ? th.on_accent : th.text, CENTER, 650);
        }
    } else if (part == SONG) {
        float a = std::min(r.h - 28, 150.f), x = r.x + 14, y = r.cy() - a / 2;
        Rc p{x, y, a, a};
        if (media.art) img(media.art.Get(), p, 20 * th.radius);
        else fill(p, 20 * th.radius, th.fill2), glyph(0xE8D6, p, a * .32f, th.dim);
        float tx = p.r() + 18, w = r.r() - tx - 18;
        text(media.any ? media.title : T(L"Nothing is playing", L"ما في إشي شغّال"), {tx, media.any ? r.cy() - 47 : r.cy() - 15, w, 28}, 18, th.text, LEFT, 650), text(media.artist, {tx, r.cy() - 20, w, 22}, 14, th.dim);
        if (media.any) {
            const wchar_t ic[] = {0xE892, (wchar_t)(media.playing ? 0xE769 : 0xE768), 0xE893};
            for (int i = 0; i < 3; ++i) {
                Rc b{tx + i * 46.f, r.cy() + 9, 38, 36};
                uint64_t k = id("sb", i);
                fill(b, 12 * th.radius, fade(i == 1 ? th.accent : th.fill2, i == 1 ? .85f + .15f * hov(k) : .4f + .6f * hov(k)));
                glyph(ic[i], b, 14, i == 1 ? th.on_accent : th.text), hit(k, b, [i](const Ev&) { media_cmd(i - 1); });
            }
        }
    } else if (part == SKY) {
        if (!weather.ok) { text(T(L"Looking at the sky...", L"بشوف الجو..."), r, 15, th.dim, CENTER); return; }
        float x = r.x + 22, w = r.w - 44, y = r.cy() - 88;
        emoji(weather_emoji(weather.code, weather.day), {x, y, 66, 66}, 48), text(fmt(L"%.0f°", weather.t), {x + 78, y - 2, 130, 66}, 50, th.text, LEFT, 600);
        text(weather.city, {x + 190, y + 8, w - 190, 26}, 17, th.text, RIGHT, 600), text(weather_text(weather.code), {x + 190, y + 34, w - 190, 24}, 14, th.dim, RIGHT);
        int n = std::min(6, (int)weather.days.size() - 1);
        for (int i = 0; i < n; ++i) {
            auto& d = weather.days[i + 1];
            Rc c{x + i * w / n, y + 82, w / n, 90};
            text(d.name, {c.x, c.y, c.w, 20}, 13, th.dim, CENTER), emoji(weather_emoji(d.code, true), {c.x, c.y + 20, c.w, 32}, 21);
            text(fmt(L"%.0f°", d.hi), {c.x, c.y + 52, c.w, 20}, 14.5f, th.text, CENTER, 600), text(fmt(L"%.0f°", d.lo), {c.x, c.y + 71, c.w, 18}, 12, th.dim, CENTER);
        }
    } else {
        text(T(L"To do", L"المهام"), {r.x + 24, r.y + 16, r.w - 48, 28}, 19, th.text, LEFT, 700);
        int left_ = 0, room = std::max(1, (int)((r.h - 112) / 36));
        for (auto& t : todos) left_ += !t.done;
        if (left_) text(std::to_wstring(left_), {r.x + 24, r.y + 16, r.w - 48, 28}, 15, th.accent, RIGHT, 700);
        if (todos.empty()) text(T(L"All done.", L"كله خالص."), {r.x + 24, r.y + 52, r.w - 48, 30}, 15, th.dim);
        for (int i = 0; i < std::min(room, (int)todos.size()); ++i) {
            float y = r.y + 50 + i * 36.f;
            uint64_t k = id("sd", i);
            Rc b{r.x + 24, y + 6, 21, 21};
            if (hov(k) > .01f) fill({r.x + 12, y, r.w - 24, 34}, 11 * th.radius, fade(th.fill, hov(k)));
            fill(b, 7, todos[i].done ? th.accent : th.fill2);
            if (todos[i].done) glyph(0xE73E, b, 11, th.on_accent);
            text(todos[i].t, {r.x + 56, y, r.w - 82, 33}, 15.5f, todos[i].done ? th.dim : th.text);
            hit(k, {r.x + 12, y, r.w - 24, 34}, [this, i](const Ev&) { if (i < (int)todos.size()) todos[i].done = !todos[i].done, todos_save(), panels_touch(), cards_tick(true), touch(); });
        }
        note.enter = [this] { if (wstring t = trim(note.t); !t.empty()) todos.insert(todos.begin(), {t, false}), note.put(L""), todos_save(), panels_touch(), cards_tick(true), touch(); };
        field(id("snew"), {r.x + 16, r.b() - 54, r.w - 32, 40}, note, T(L"Add something and press Enter", L"أضف مهمة واكبس Enter"), 0xE710);
    }
}

// ================================================================ when it is there
static bool busy(HMONITOR m) { // somebody uses that screen
    for (auto& w : wins) if (IsWindow(w.h) && !IsIconic(w.h) && IsWindowVisible(w.h) && MonitorFromWindow(w.h, MONITOR_DEFAULTTONEAREST) == m) return true;
    return false;
}
static void cards_there(HMONITOR m, bool on) { // the cards of that screen give way to the board
    for (auto* s : surfaces) if (s->stays && !s->lays_itself && s->mon == m && !s->dead && !s->closing && !dynamic_cast<Tile*>(s) && s->shown != on) on ? s->show(true) : s->hide(false);
}
static void down(Board& b, bool animated) {
    if (!b.back) return;
    b.back->hide(animated);
    for (auto* t : b.v) t->hide(animated);
    b.back = nullptr, b.v.clear();
    cards_there(b.m, true);
}
static void up(Board& b) {
    if (b.back) return;
    vector<int> want;
    for (int i = 0; i < PARTS; ++i) if (cfg.b(parts[i].key, true)) want.push_back(i);
    float s = dpi_of(b.m);
    cards_there(b.m, false);
    for (auto& p : lay(b.r, s, want, ar)) {
        auto* t = new Tile;
        int w = p.r.right - p.r.left, h = p.r.bottom - p.r.top;
        t->part = p.part, t->mon = b.m, t->rtl = ar, t->s = std::clamp(std::min(w / parts[p.part].w, h / parts[p.part].h), .4f, 4.f); // drawn as large as there is room
        t->create(false), t->place(p.r.left, p.r.top, w, h);
        SetWindowPos(t->h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE), t->set = true;
        b.v.push_back(t);
    }
    b.back = new Sheet, b.back->mon = b.m, b.back->s = s, b.back->rtl = ar;
    b.back->create(false), b.back->place(b.r.left, b.r.top, b.r.right - b.r.left, b.r.bottom - b.r.top);
    SetWindowPos(b.back->h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); // last, so it is the lowest
    b.back->show(true);
    for (auto* t : b.v) t->show(true);
}
void side_windows() {
    ULONGLONG n = GetTickCount64();
    for (auto& b : boards) {
        if (busy(b.m)) { b.free_since = 0, b.away = false; if (b.back) down(b, true); continue; }
        if (!b.free_since) b.free_since = n;
        if (b.away) { if (b.back) down(b, true); }
        else if (b.back) cards_there(b.m, false); // they may have been made anew
        else if (n - b.free_since >= 900) up(b);
    }
}
void side_sync() {
    for (auto& b : boards) down(b, false);
    boards.clear();
    if (demo || !cfg.b("side.on", false)) return;
    auto ms = screens_all();
    auto v = cfg.list("side.screens");
    for (size_t i = 0; i < ms.size(); ++i) {
        bool it = v.empty() ? i == (ms.size() > 1 ? 1 : 0) : std::find(v.begin(), v.end(), mon_name(ms[i])) != v.end(); // nothing chosen: the first beside the main one
        if (!it) continue;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(ms[i], &mi);
        boards.push_back({ms[i], mi.rcMonitor}), boards.back().free_since = 1;
    }
    side_windows();
}
void side_tick(bool locked) {
    if (boards.empty() || locked || calm_on) return;
    static wstring minute, song, list;
    static int sky = 0;
    side_windows();
    wstring m = time_text(), so = media.title + L"|" + media.artist + (media.playing ? L"1" : L"0") + std::to_wstring(media.pic), l;
    for (auto& t : todos) l += t.t + (t.done ? L"\1" : L"\2");
    int k = weather.ok ? weather.code * 1000 + (int)std::lround(weather.t) + 1 : 0;
    bool pr = pray_ready() && pray_now().stage; // then it counts
    for (auto& b : boards) for (auto* t : b.v)
        if (t->part == SONG ? so != song : t->part == TODO ? l != list : t->part == SKY ? k != sky || m != minute : m != minute || (t->part == PRAY && pr)) t->touch();
    minute = m, song = so, list = l, sky = k;
}
void side_flip() { cfg.set("side.on", !cfg.b("side.on", false)); }
void side_end() { for (auto& b : boards) down(b, false); boards.clear(); }
void side_rows(Surface& u, Rows& s) {
    s.head(T(L"A screen as a board", L"شاشة كلوحة"));
    s.sw(T(L"Board on a screen that is empty", L"لوحة على الشاشة الفاضية"), T(L"A large clock and more. It goes as soon as a window opens there, and comes back afterwards.", L"ساعة كبيرة وأشياء ثانية. بتروح أول ما تفتح نافذة هناك، وبترجع بعدها."), "side.on", false);
    if (!cfg.b("side.on", false)) return;
    screens_row(u, s, T(L"Which screens", L"أي شاشات"), T(L"1 is the main one. None chosen: the first of the others", L"1 هي الرئيسية. إذا ما اخترت: أول وحدة من الباقي"), "side.screens", false);
    for (auto& p : parts) s.sw(T(p.en, p.arb), L"", p.key, true);
    s.pick(T(L"Behind it", L"وراها"), L"", "side.back", L"glass", {{L"glass", T(L"Blurred", L"مبلور")}, {L"black", T(L"Black", L"أسود")}, {L"none", T(L"Wallpaper", L"الخلفية")}});
}
bool selftest_side() {
    bool ok = true;
    RECT rs[] = {{0, 0, 1920, 1080}, {-1440, 119, 0, 1019}, {0, 0, 1080, 1920}, {1920, 0, 5760, 2160}, {0, 0, 1366, 768}, {-3440, 0, 0, 1440}, {0, 0, 800, 600}};
    for (auto& r : rs) for (float s : {1.f, 1.25f, 1.5f, 2.f}) for (int bits = 1; bits < 1 << PARTS; ++bits) for (bool rtl : {false, true}) {
        vector<int> want;
        for (int i = 0; i < PARTS; ++i) if (bits >> i & 1) want.push_back(i);
        auto v = lay(r, s, want, rtl);
        ok &= v.size() == want.size();
        for (size_t i = 0; i < v.size(); ++i) {
            auto& a = v[i].r;
            ok &= a.left >= r.left && a.right <= r.right && a.top >= r.top && a.bottom <= r.bottom && a.right - a.left > 60 && a.bottom - a.top > 30;
            for (size_t j = 0; j < i; ++j) { RECT x; ok &= !IntersectRect(&x, &a, &v[j].r) && v[i].part != v[j].part; }
        }
    }
    return ok;
}
#ifdef BARQ_PROF
void test_side(int n) { // 0: there at once, 1: as if somebody needed the screen
    for (auto& b : boards) if (n == 0) down(b, false), up(b); else down(b, true), b.free_since = 0;
}
#endif
