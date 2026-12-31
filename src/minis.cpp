// Small games for a short break: 2048, snake, mines, pairs and a new board of lights every day. The rules are plain
// structs without a window. Nothing runs by itself: a timer only while a round needs one, none once the window has
// lost the keyboard, and then nothing is painted either.
#include "core.h"
#include <bit>
#include <deque>

namespace {
struct Dice { // the same number gives the same game
    uint32_t s;
    explicit Dice(uint32_t seed) : s(seed * 2654435761u ^ 0x9e3779b9u) { for (int i = 0; i < 4; ++i) next(); }
    uint32_t next() { s += 0x9e3779b9u; uint32_t z = s; z = (z ^ z >> 16) * 0x85ebca6bu, z = (z ^ z >> 13) * 0xc2b2ae35u; return z ^ z >> 16; }
    int of(int n) { return (int)(next() % (unsigned)n); }
};
struct Cell { int x, y; bool operator==(const Cell&) const = default; };

struct Slide { // 2048
    struct Tile { int v = 0, x = 0, y = 0; bool grown = false; };
    Tile t[16];
    int score = 0;
    int at(int x, int y) const { for (int i = 0; i < 16; ++i) if (t[i].v && t[i].x == x && t[i].y == y) return i; return -1; }
    int add(Dice& d) { // returns its number
        vector<Cell> free;
        for (int i = 0; i < 16; ++i) if (at(i % 4, i / 4) < 0) free.push_back({i % 4, i / 4});
        if (free.empty()) return -1;
        Cell c = free[d.of((int)free.size())];
        for (int i = 0; i < 16; ++i) if (!t[i].v) { t[i] = {d.of(10) ? 2 : 4, c.x, c.y}; return i; }
        return -1;
    }
    bool go(int dir) { // 0 left 1 up 2 right 3 down; false: nothing moves
        bool flat = dir == 0 || dir == 2, back = dir > 1, moved = false;
        for (auto& q : t) q.grown = false;
        for (int l = 0; l < 4; ++l) {
            int to = 0, last = -1;
            for (int n = 0; n < 4; ++n) {
                int p = back ? 3 - n : n, i = flat ? at(p, l) : at(l, p);
                if (i < 0) continue;
                if (last >= 0 && t[last].v == t[i].v && !t[last].grown) { t[last].v *= 2, t[last].grown = true, score += t[last].v, t[i].v = 0, moved = true; continue; }
                int& c = flat ? t[i].x : t[i].y;
                int q = back ? 3 - to : to;
                moved |= c != q, c = q, last = i, ++to;
            }
        }
        return moved;
    }
    bool stuck() const {
        for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
            int i = at(x, y), r = x < 3 ? at(x + 1, y) : -2, d = y < 3 ? at(x, y + 1) : -2;
            if (i < 0 || r == -1 || d == -1 || (r >= 0 && t[r].v == t[i].v) || (d >= 0 && t[d].v == t[i].v)) return false;
        }
        return true;
    }
    int top() const { int m = 0; for (auto& q : t) m = std::max(m, q.v); return m; }
};
struct Snake {
    static constexpr int W = 17, H = 13;
    std::deque<Cell> b; // the head first
    vector<int> want;   // turns that wait, two at most: quick fingers
    int dir = 2;
    Cell food{};
    void feed(Dice& d) { vector<Cell> f; for (int i = 0; i < W * H; ++i) if (Cell c{i % W, i / W}; std::find(b.begin(), b.end(), c) == b.end()) f.push_back(c); food = f.empty() ? Cell{-1, -1} : f[d.of((int)f.size())]; }
    void start(Dice& d) { b = {{5, 6}, {4, 6}, {3, 6}}, dir = 2, want.clear(), feed(d); }
    void turn(int d) { int from = want.empty() ? dir : want.back(); if (want.size() < 2 && d != from && d != (from + 2) % 4) want.push_back(d); }
    enum { ON, ATE, HIT_, FULL };
    int step(Dice& d) {
        if (!want.empty()) dir = want[0], want.erase(want.begin());
        Cell h = b.front();
        (dir % 2 ? h.y : h.x) += dir > 1 ? 1 : -1;
        bool eats = h == food;
        auto end = eats ? b.end() : b.end() - 1; // the tip of the tail moves on
        if (h.x < 0 || h.y < 0 || h.x >= W || h.y >= H || std::find(b.begin(), end, h) != end) return HIT_;
        b.push_front(h);
        if (!eats) { b.pop_back(); return ON; }
        feed(d);
        return food.x < 0 ? FULL : ATE;
    }
    int score() const { return (int)b.size() - 3; }
};
struct Mines {
    int w = 9, h = 9, n = 10, state = 0; // state: 0 nothing opened yet, 1 running, 2 won, 3 one went off
    vector<char> mine, open, flag;
    void start(int w_, int h_, int n_) { w = w_, h = h_, n = n_, state = 0, mine.assign(w * h, 0), open = flag = mine; }
    template<class F> void around(int i, F f) const { for (int y = -1; y < 2; ++y) for (int x = -1; x < 2; ++x) if (int X = i % w + x, Y = i / w + y; (x || y) && X >= 0 && Y >= 0 && X < w && Y < h) f(Y * w + X); }
    int near_(int i) const { int c = 0; around(i, [&](int j) { c += mine[j]; }); return c; }
    int flags() const { return (int)std::count(flag.begin(), flag.end(), 1); }
    void lay(int first, Dice& d) { // never under or beside the first one
        vector<int> v;
        for (int i = 0; i < w * h; ++i) if (abs(i % w - first % w) > 1 || abs(i / w - first / w) > 1) v.push_back(i);
        for (int k = 0; k < n && !v.empty(); ++k) { int j = d.of((int)v.size()); mine[v[j]] = 1, v[j] = v.back(), v.pop_back(); }
        state = 1;
    }
    void show(int i) {
        vector<int> todo{i};
        while (!todo.empty()) {
            int j = todo.back();
            todo.pop_back();
            if (open[j] || flag[j]) continue;
            open[j] = 1;
            if (mine[j]) { state = 3; return; }
            if (!near_(j)) around(j, [&](int k) { if (!open[k]) todo.push_back(k); });
        }
        if (std::count(open.begin(), open.end(), 1) == w * h - (int)std::count(mine.begin(), mine.end(), 1)) state = 2;
    }
    void press(int i, Dice& d) {
        if (state > 1 || flag[i]) return;
        if (!state) lay(i, d);
        if (!open[i]) return show(i);
        int f = 0; // an open number with all its flags opens the rest around it
        around(i, [&](int j) { f += flag[j]; });
        if (near_(i) && f == near_(i)) around(i, [&](int j) { if (state == 1 && !flag[j]) show(j); });
    }
    void mark(int i) { if (state < 2 && !open[i]) flag[i] = !flag[i]; }
};
struct Pairs {
    int w = 4, h = 4, a = -1, b = -1, moves = 0;
    vector<int> kind;
    vector<char> got;
    void start(int w_, int h_, Dice& d) {
        w = w_, h = h_, a = b = -1, moves = 0, kind.clear(), got.assign(w * h, 0);
        vector<int> k(16); for (int i = 0; i < 16; ++i) k[i] = i;
        for (int i = 15; i > 0; --i) std::swap(k[i], k[d.of(i + 1)]);
        for (int i = 0; i < w * h; ++i) kind.push_back(k[i / 2]);
        for (int i = w * h - 1; i > 0; --i) std::swap(kind[i], kind[d.of(i + 1)]);
    }
    bool up(int i) const { return got[i] || i == a || i == b; }
    int press(int i) { // 0 nothing 1 the first of two 2 a pair 3 not a pair: they turn back in a moment
        if (b >= 0) a = b = -1;
        if (got[i] || i == a) return 0;
        if (a < 0) { a = i; return 1; }
        ++moves;
        if (kind[i] == kind[a]) { got[i] = got[a] = 1, a = -1; return 2; }
        b = i;
        return 3;
    }
    bool done() const { return std::all_of(got.begin(), got.end(), [](char c) { return c; }); }
};
struct Lights { // a press turns a light and the ones beside it; all of them are to go out
    uint32_t on = 0, first = 0;
    int moves = 0, best = 0;
    static uint32_t cross(int i) { uint32_t m = 1u << i; int x = i % 5; if (x) m |= 1u << (i - 1); if (x < 4) m |= 1u << (i + 1); if (i > 4) m |= 1u << (i - 5); if (i < 20) m |= 1u << (i + 5); return m; }
    static uint32_t all(uint32_t presses) { uint32_t o = 0; for (int i = 0; i < 25; ++i) if (presses >> i & 1) o ^= cross(i); return o; }
    static uint32_t quiet(int n) { static const uint32_t q[4] = {0, 21u | 21u << 5 | 21u << 15 | 21u << 20, 27u | 27u << 10 | 27u << 20, 0}; return n == 3 ? q[1] ^ q[2] : q[n]; }
    static int least(uint32_t presses) { int m = 25; for (int n = 0; n < 4; ++n) m = std::min(m, (int)std::popcount(presses ^ quiet(n))); return m; }
    void start(int day) { // for everybody the same on one day, and it always works out
        Dice d(day);
        uint32_t p;
        do p = d.next() & 0x1ffffff; while (least(p) < 6 || least(p) > 9);
        best = least(p), on = first = all(p), moves = 0;
    }
    void press(int i) { if (on) on ^= cross(i), ++moves; }
};

}
// ================================================================ the window
enum { G_NONE, G_SLIDE, G_SNAKE, G_MINES, G_PAIRS, G_LIGHTS, GAMES };
static const struct { const wchar_t *id, *emo, *en, *arb, *en2, *arb2; unsigned col; } games[GAMES] = {
    {},
    {L"2048", L"\U0001F522", L"2048", L"2048", L"Push equal ones together", L"ادفش المتشابهات على بعض", 0xf2a65a},
    {L"snake", L"\U0001F40D", L"Snake", L"الأفعى", L"Eat, grow, mind the wall", L"كُل وطوِّل، ودير بالك من الحيط", 0x59c36a},
    {L"mines", L"\U0001F4A3", L"Mines", L"الألغام", L"Right click sets a flag", L"كبسة يمين بتحط علم", 0x6f8dff},
    {L"pairs", L"\U0001F0CF", L"Pairs", L"أزواج", L"Two of each, face down", L"من كل صورة ثنتين مقلوبات", 0xe07bd0},
    {L"lights", L"\U0001F4A1", L"Lights of the day", L"أضواء اليوم", L"One new board every day", L"لوح جديد كل يوم", 0xffc94f}};
static const wchar_t* const cards_[16] = {L"\U0001F355", L"\U0001F680", L"\U0001F33B", L"\U0001F40C", L"\U0001F3B8", L"\U0001F349", L"\U0001F98A", L"⚽", L"\U0001F308", L"\U0001F382", L"\U0001F984", L"\U0001F335", L"\U0001F419", L"\U0001F3A7", L"\U0001F42A", L"\U0001F9E9"};
static wstring last_day() { return cfg.s("mini.lights"); }
static constexpr UINT_PTR T_MINI = 330;
static int best(const char* k) { return _wtoi(cfg.s(k).c_str()); }

namespace {
struct MiniWin : WinFrame {
    int g = G_NONE, cur = 0, size = 0;
    bool keys = false, paused = false, over_ = false, won = false, record = false, waiting = true;
    int secs = 0, running = 0; // the timer: how many milliseconds
    Dice dice{GetTickCount()};
    Slide sl;
    Snake sn;
    Mines mi;
    Pairs pa;
    Lights li;
    MiniWin() : WinFrame(0xE7FC, T(L"Small games", L"ألعاب صغيرة")) { cfg_read(); }
    void cfg_read() { size = cfg.b("mini.big", false); }
    const char* key_() const { return g == G_SLIDE ? "mini.best.2048" : g == G_SNAKE ? "mini.best.snake" : g == G_MINES ? size ? "mini.best.mines2" : "mini.best.mines" : size ? "mini.best.pairs2" : "mini.best.pairs"; }
    void clock_(int ms) { if (ms != running) running = ms, ms ? (void)SetTimer(h, T_MINI, ms, nullptr) : (void)KillTimer(h, T_MINI); }
    void need() { // the timer only while something goes on by itself
        clock_(paused || over_ ? 0 : g == G_SNAKE && !waiting ? std::max(78, 155 - sn.score() * 3) : g == G_MINES && mi.state == 1 ? 1000 : g == G_PAIRS && pa.b >= 0 ? 850 : 0);
    }
    void begin(int n) {
        if (g == G_SLIDE && n != G_SLIDE) store();
        if (n && n != g) scroll = 0;
        g = n, cur = 0, keys = false, paused = over_ = won = record = false, waiting = true, secs = 0;
        if (g == G_SLIDE) { sl = {}; two(); two(); }
        if (g == G_SNAKE) sn.start(dice);
        if (g == G_MINES) size ? mi.start(14, 14, 32) : mi.start(9, 9, 10);
        if (g == G_PAIRS) size ? pa.start(6, 5, dice) : pa.start(4, 4, dice);
        if (g == G_LIGHTS) li.start(day_stamp(today())), over_ = won = last_day() == std::to_wstring(day_stamp(today()));
        if (g == G_LIGHTS && won) li.on = 0;
        need(), touch();
    }
    void pick(int n) { begin(n); if (n == G_SLIDE) load(); }
    void two() { if (int i = sl.add(dice); i >= 0) set_to(id("tx", i), (float)sl.t[i].x), set_to(id("ty", i), (float)sl.t[i].y), set_to(id("tz", i), .3f); }
    void store() { // 2048 waits as it is
        wstring o = std::to_wstring(sl.score);
        for (int i = 0; i < 16; ++i) { int k = sl.at(i % 4, i / 4); o += fmt(L",%d", k < 0 ? 0 : sl.t[k].v); }
        if (!demo) cfg.keep("mini.2048", over_ ? wstring() : o);
    }
    void load() {
        auto f = split(cfg.s("mini.2048"), L',');
        if (f.size() != 17) return;
        Slide q;
        int n = 0;
        for (int i = 0; i < 16; ++i) { int v = _wtoi(f[i + 1].c_str()); if (v < 0 || v > 1 << 20 || v & (v - 1) || v == 1) return; if (v) q.t[n] = {v, i % 4, i / 4}, set_to(id("tx", n), (float)(i % 4)), set_to(id("ty", n), (float)(i / 4)), set_to(id("tz", n), 1), ++n; }
        if (n > 1 && !q.stuck()) q.score = std::max(0, _wtoi(f[0].c_str())), sl = q;
    }
    void end(bool good, int value, bool less) {
        over_ = true, won = good;
        if (g != G_LIGHTS && good && value > 0) { const char* k = key_(); if (int b = best(k); !b || (less ? value < b : value > b)) record = b > 0, demo ? void() : cfg.keep(k, std::to_wstring(value)); }
        if (good && (record || g != G_SLIDE)) tone(TONE_NOTE); // silent as long as the soft sounds are off
        need(), touch();
    }
    void slide(int d) {
        if (over_) return;
        int was = sl.top();
        if (!sl.go(d)) return;
        for (int i = 0; i < 16; ++i) if (sl.t[i].v && sl.t[i].grown) set_to(id("tz", i), 1.22f);
        two();
        if (int t = sl.top(); t > was && t >= 512) deed(fmt(L"tile:%d", t));
        if (int b = best("mini.best.2048"); sl.score > b && !demo) record = b > 0, cfg.keep("mini.best.2048", std::to_wstring(sl.score));
        if (sl.stuck()) end(sl.top() >= 2048, 0, false);
        touch();
    }
    void mine_(int i, bool flag) {
        if (over_) return;
        flag ? mi.mark(i) : mi.press(i, dice);
        if (mi.state == 2) deed(L"mines"), end(true, std::max(1, secs), true);
        if (mi.state == 3) end(false, 0, true);
        need(), touch();
    }
    void pair_(int i) {
        if (over_) return;
        if (int q = pa.press(i); q == 3) running = 0; // a full moment to look at them
        if (pa.done()) end(true, pa.moves, true);
        need(), touch();
    }
    void light_(int i) {
        if (over_) return;
        li.press(i), touch();
        if (li.on) return;
        int d = day_stamp(today());
        if (last_day() != std::to_wstring(d) && !demo) cfg.keep("mini.lights", std::to_wstring(d)), deed(L"lights");
        end(true, 0, true);
    }
    void resume() { paused = false, need(), touch(); }
    void again() { if (g == G_LIGHTS) li.on = li.first, li.moves = 0, over_ = won = false, touch(); else begin(g); }
    bool key(WPARAM k) override {
        if (k == VK_ESCAPE) { if (g) begin(G_NONE); else hide(true); return true; }
        if (paused) { resume(); return true; }
        int d = k == VK_LEFT || k == 'A' ? 0 : k == VK_UP || k == 'W' ? 1 : k == VK_RIGHT || k == 'D' ? 2 : k == VK_DOWN || k == 'S' ? 3 : -1;
        bool go = k == VK_RETURN || k == VK_SPACE;
        if (!g) {
            int n = cur + (d == 1 ? -1 : d == 3 ? 1 : 0);
            if (d >= 0) keys = true, cur = std::clamp(n, 0, GAMES - 2), touch();
            if (go) pick(cur + 1);
            return d >= 0 || go;
        }
        if (k == 'N' || (over_ && go)) { again(); return true; }
        if (over_) return false;
        if (g == G_SLIDE) { if (d >= 0) slide(d); return d >= 0; }
        if (g == G_SNAKE) {
            if (d >= 0) { if (waiting) waiting = false, d != 0 ? sn.turn(d) : void(), need(), touch(); else sn.turn(d); }
            else if (go) waiting = !waiting, need(), touch();
            return d >= 0 || go;
        }
        int w = g == G_MINES ? mi.w : g == G_PAIRS ? pa.w : 5, hh = g == G_MINES ? mi.h : g == G_PAIRS ? pa.h : 5;
        if (d >= 0) {
            int x = cur % w, y = cur / w;
            if (keys) (d % 2 ? y : x) += d > 1 ? 1 : -1;
            keys = true, cur = std::clamp(y, 0, hh - 1) * w + std::clamp(x, 0, w - 1), touch();
            return true;
        }
        if (go || (g == G_MINES && k == 'F')) { keys = true, g == G_MINES ? mine_(cur, k == 'F') : g == G_PAIRS ? pair_(cur) : light_(cur); return true; }
        return false;
    }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& d) override {
        if (m == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE && ((g == G_SNAKE && !waiting) || (g == G_MINES && mi.state == 1)) && !over_) paused = true, need(), touch();
        if (m == WM_TIMER && w == T_MINI) {
            d = true;
            if (paused || over_) return clock_(0), 0;
            if (g == G_MINES) ++secs, touch();
            else if (g == G_PAIRS) pa.a = pa.b = -1, clock_(0), touch();
            else if (g == G_SNAKE) {
                int r = sn.step(dice);
                if (r == Snake::ATE) tone(TONE_WHEEL);
                if (r == Snake::HIT_ || r == Snake::FULL) end(sn.score() > 0, sn.score(), false);
                need(), touch();
            }
            return 0;
        }
        return WinFrame::message(m, w, l, d);
    }
    void closed() override;

    // ------------------------------------------------------------ what it looks like
    static Col dark(Col c, float a) { return mix(c, rgb(0x0b0d18), a); }
    void focus_(Rc r, float rad) { if (keys) stroke(r.in(1), rad, th.accent, 2.6f); }
    void menu(Rc r) {
        text(T(L"A short break. Arrows or the mouse, Esc goes back.", L"استراحة قصيرة. بالأسهم أو بالماوس، وEsc بترجع."), {r.x + 2, r.y, r.w, 24}, 14, th.dim);
        float y = r.y + 38, hh = 88;
        for (int i = 1; i < GAMES; ++i, y += hh + 10) {
            auto& a = games[i];
            uint64_t k = id("mpick", i);
            Rc q{r.x, y, r.w, hh};
            float o = hov(k);
            Col c = rgb(a.col);
            fill(q, 18 * th.radius, mix(th.fill, th.fill2, o)), focus_i(q, i - 1);
            fill({q.x + 14, q.y + 14, 60, 60}, 17 * th.radius, fade(c, th.light ? .34f : .26f)), emoji(a.emo, {q.x + 14, q.y + 14, 60, 60}, 30 + 3 * o);
            text(T(a.en, a.arb), {q.x + 92, q.y + 20, q.w - 240, 26}, 17, th.text, LEFT, 700), text(T(a.en2, a.arb2), {q.x + 92, q.y + 46, q.w - 240, 22}, 13, th.dim);
            wstring b;
            if (i == G_SLIDE && best("mini.best.2048")) b = std::to_wstring(best("mini.best.2048"));
            if (i == G_SNAKE && best("mini.best.snake")) b = std::to_wstring(best("mini.best.snake"));
            if (i == G_MINES && best(size ? "mini.best.mines2" : "mini.best.mines")) b = time_(best(size ? "mini.best.mines2" : "mini.best.mines"));
            if (i == G_PAIRS && best(size ? "mini.best.pairs2" : "mini.best.pairs")) b = fmt(T(L"%d moves", L"%d محاولة"), best(size ? "mini.best.pairs2" : "mini.best.pairs"));
            if (i == G_LIGHTS) b = last_day() == std::to_wstring(day_stamp(today())) ? T(L"Solved", L"محلول") : T(L"New", L"جديد");
            if (!b.empty()) text(b, {q.r() - 140, q.y + 20, 120, 26}, 16, i == G_LIGHTS ? th.accent : th.text, RIGHT, 700), i != G_LIGHTS ? text(T(L"Best", L"الأحسن"), {q.r() - 140, q.y + 46, 120, 20}, 12, th.dim, RIGHT) : void();
            hit(k, q, [this, i](const Ev&) { pick(i); });
        }
    }
    void focus_i(Rc q, int i) { if (keys && cur == i) stroke(q.in(1), 18 * th.radius, th.accent, 2.4f); }
    static wstring time_(int s) { return fmt(L"%d:%02d", s / 60, s % 60); }
    void figure(float x, float y, const wchar_t* n, const wstring& v) { fill({x, y, 104, 44}, 12 * th.radius, th.fill), text(n, {x + 4, y + 4, 96, 16}, 11, th.dim, CENTER, 600), text(v, {x + 4, y + 18, 96, 24}, 17, th.text, CENTER, 700); }
    void paint() override {
        Rc r = frame_();
        if (!g) return menu(r);
        iconbtn(id("mback"), {r.x, r.y + 4, 36, 36}, ar ? 0xE72A : 0xE72B, [this] { begin(G_NONE); }, T(L"All games", L"كل الألعاب"), 14);
        text(T(games[g].en, games[g].arb), {r.x + 46, r.y, 170, 44}, 18, th.text, LEFT, 700);
        float fx = r.r() - 104;
        if (g == G_LIGHTS) figure(fx, r.y, T(L"Can be done in", L"بتنحل بـ"), std::to_wstring(li.best)), figure(fx - 112, r.y, T(L"Your moves", L"حركاتك"), std::to_wstring(li.moves));
        else {
            int b = best(key_());
            figure(fx, r.y, T(L"Best", L"الأحسن"), !b ? L"-" : g == G_MINES ? time_(b) : std::to_wstring(b));
            figure(fx - 112, r.y, g == G_MINES ? T(L"Time", L"الوقت") : g == G_PAIRS ? T(L"Moves", L"المحاولات") : T(L"Score", L"النقاط"), g == G_SLIDE ? std::to_wstring(sl.score) : g == G_SNAKE ? std::to_wstring(sn.score()) : g == G_MINES ? time_(secs) : std::to_wstring(pa.moves));
            if (g == G_MINES) figure(fx - 224, r.y, T(L"Left", L"الباقي"), std::to_wstring(mi.n - mi.flags()));
        }
        // below: what to press
        Rc low{r.x, r.b() - 38, r.w, 38};
        button(id("mnew"), {low.x, low.y, 150, 38}, 0xE72C, g == G_LIGHTS ? T(L"From the start", L"من الأول") : T(L"New game", L"لعبة جديدة"), [this] { again(); });
        if (g == G_MINES || g == G_PAIRS) segs(id("msize"), {low.r() - 200, low.y, 200, 38}, {T(L"Small", L"صغيرة"), T(L"Large", L"كبيرة")}, size, [this](int n) { size = n, cfg.keep("mini.big", n ? L"1" : L"0"), begin(g); });
        else text(g == G_LIGHTS ? T(L"Put them all out", L"طفّيهم كلهم") : g == G_SLIDE ? T(L"Arrows push", L"الأسهم بتدفش") : T(L"Arrows, space waits", L"بالأسهم، والمسافة بتوقّف"), {low.x + 160, low.y, low.w - 162, 38}, 13, th.dim, RIGHT);
        // the board is the same from left to right in every language
        bool was = rtl;
        rtl = false;
        Rc a{r.x, r.y + 58, r.w, r.h - 58 - 50};
        if (was) a.x = W() - r.r();
        g == G_SLIDE ? p_slide(a) : g == G_SNAKE ? p_snake(a) : g == G_MINES ? p_mines(a) : g == G_PAIRS ? p_pairs(a) : p_lights(a);
        rtl = was;
        if (paused || over_) {
            Rc q{r.x + r.w / 2 - 150, a.cy() - 62, 300, 124};
            wstring t = paused ? T(L"Paused", L"موقّفة") : won ? record ? T(L"A new best!", L"رقم جديد!") : T(L"Well done!", L"يعطيك العافية!") : T(L"Once more?", L"كمان مرة؟");
            wstring u = paused ? T(L"Any key goes on", L"أي زر بيكمّل") : g == G_LIGHTS ? T(L"A new board comes tomorrow", L"بكرا في لوح جديد") : T(L"Enter begins a new one", L"Enter بتبدأ وحدة جديدة");
            shadow(q, 24 * th.radius, 16, .16f), fill(q, 24 * th.radius, th.light ? rgb(0xffffff, .97f) : rgb(0x1b1d2a, .97f)), stroke(q, 24 * th.radius, th.line);
            emoji(paused ? L"⏸️" : won ? L"\U0001F389" : L"\U0001F331", {q.x, q.y + 12, q.w, 36}, 26), text(t, {q.x, q.y + 50, q.w, 30}, 19, th.text, CENTER, 700), text(u, {q.x, q.y + 80, q.w, 24}, 13, th.dim, CENTER);
            hit(id("mgo"), q, [this](const Ev&) { paused ? resume() : again(); });
        }
    }
    void p_slide(Rc a) {
        float z = std::min(a.w, a.h), c = (z - 10) / 4;
        Rc b{a.cx() - z / 2, a.y, z, z};
        fill(b, 20 * th.radius, th.fill2);
        auto at = [&](float x, float y) { return Rc{b.x + 5 + x * c, b.y + 5 + y * c, c, c}.in(5); };
        for (int i = 0; i < 16; ++i) fill(at((float)(i % 4), (float)(i / 4)), 13 * th.radius, th.fill);
        for (int i = 0; i < 16; ++i) if (auto& t = sl.t[i]; t.v) {
            static const unsigned cs[] = {0xe9e4f5, 0xd5dcff, 0xa9c4ff, 0x7fb0ff, 0x5fc9e0, 0x58cf9a, 0xa5d65a, 0xf5cf50, 0xf7a94b, 0xf57f5b, 0xea5f9b, 0xa06af0, 0x3b3f78};
            int n = std::min(12, (int)std::bit_width((unsigned)t.v) - 2);
            float g_ = to(id("tz", i), 1, 22, .8f);
            Rc q = at(to(id("tx", i), (float)t.x, 34), to(id("ty", i), (float)t.y, 34)).in((1 - g_) * c * .4f);
            Col k = rgb(cs[n]);
            fill(q, 13 * th.radius, k), text(std::to_wstring(t.v), q, t.v < 100 ? 36.f : t.v < 1000 ? 31.f : t.v < 10000 ? 26.f : 21.f, .3f * k.r + .59f * k.g + .11f * k.b > .55f ? rgb(0x1c2038) : rgb(0xffffff), CENTER, 750);
        }
    }
    void p_snake(Rc a) {
        float c = floorf(std::min(a.w / Snake::W, a.h / Snake::H) * s) / s; // whole dots
        Rc b{a.cx() - c * Snake::W / 2, a.y + (a.h - c * Snake::H) / 2, c * Snake::W, c * Snake::H};
        fill(b.in(-5), 18 * th.radius, th.fill2), fill(b, 14 * th.radius, th.fill);
        pic(b, b.w, [&](Pic& p) {
            for (int y = 0; y < Snake::H; ++y) for (int x = y % 2; x < Snake::W; x += 2) p.rect({x * c, y * c, c, c}, th.light ? rgb(0, .025f) : rgb(0xffffff, .022f), 4);
            auto mid = [&](Cell q) { return P2{(q.x + .5f) * c, (q.y + .5f) * c}; };
            if (sn.food.x >= 0) { P2 f = mid(sn.food); p.glow(f.x, f.y, c * .9f, rgb(0xff6b5e, .35f)), p.ell(f.x, f.y + 1, c * .32f, c * .31f, rgb(0xf0524a)), p.ell(f.x - c * .1f, f.y - c * .1f, c * .08f, c * .06f, rgb(0xffffff, .7f)), p.curve({{f.x, f.y - c * .26f}, {f.x + 2, f.y - c * .44f}}, 1.8f, rgb(0x6b4a2a)), p.ell(f.x + c * .15f, f.y - c * .38f, c * .13f, c * .07f, rgb(0x6fbf4a), -20); }
            Col one = rgb(0x4fbf63), two_ = rgb(0x2f9a70);
            for (size_t i = sn.b.size(); i-- > 1;) {
                float t = i / (float)sn.b.size();
                P2 u = mid(sn.b[i]), v = mid(sn.b[i - 1]);
                p.line(u.x, u.y, v.x, v.y, c * (.78f - .3f * std::max(0.f, t - .5f)), mix(one, two_, t));
            }
            P2 e = mid(sn.b[0]);
            p.push(e.x, e.y, 1, 1, sn.dir == 0 ? 180.f : sn.dir == 1 ? -90.f : sn.dir == 3 ? 90.f : 0);
            p.ell(0, 0, c * .47f, c * .43f, rgb(0x5fd074));
            for (float q : {-1.f, 1.f}) p.ell(c * .12f, q * c * .2f, c * .13f, c * .13f, rgb(0xffffff)), p.ell(c * .17f, q * c * .2f, c * .065f, c * .075f, rgb(0x16221a));
            if (over_ && !won) p.line(c * .36f, -3, c * .4f, 3, 1.6f, rgb(0x16221a)); else p.line(c * .47f, 0, c * .66f, 0, 1.8f, rgb(0xf0524a));
            p.pop();
        });
        if (waiting && !over_) text(T(L"Press an arrow to begin", L"اكبس سهم لتبدأ"), {b.x, b.b() - 56, b.w, 24}, 14, th.dim, CENTER, 600);
        hit(id("msn"), b, [this](const Ev&) { waiting = !waiting, need(), touch(); });
    }
    void p_mines(Rc a) {
        float c = floorf(std::min(a.w / mi.w, a.h / mi.h) * s) / s, x0 = a.cx() - c * mi.w / 2, y0 = a.y + (a.h - c * mi.h) / 2;
        static const unsigned cs[] = {0, 0x5b9bff, 0x4fbf73, 0xf0645a, 0x9d7bff, 0xf0a03a, 0x35bcc4, 0xe066b0, 0x8a8f9c};
        for (int i = 0; i < mi.w * mi.h; ++i) {
            Rc q = Rc{x0 + i % mi.w * c, y0 + i / mi.w * c, c, c}.in(1.5f);
            float rad = 7 * th.radius;
            uint64_t k = id("mine", i);
            bool bomb = mi.mine[i] && mi.state > 1;
            if (mi.open[i] && !mi.mine[i]) { fill(q, rad, fade(th.fill, .55f)); if (int n = mi.near_(i)) text(std::to_wstring(n), q, c * .48f, th.light ? dark(rgb(cs[n]), .22f) : mix(rgb(cs[n]), rgb(0xffffff), .18f), CENTER, 750); }
            else {
                fill(q, rad, mi.open[i] ? rgb(0xf0645a, .85f) : fade(mix(rgb(0x6f8dff), rgb(0xffffff), hot == k ? .3f : .0f), th.light ? .50f : .42f));
                if (bomb && !mi.flag[i]) emoji(mi.state == 2 ? L"\U0001F33C" : L"\U0001F4A3", q, c * .48f);
                else if (mi.flag[i]) emoji(mi.state == 3 && !mi.mine[i] ? L"❌" : L"\U0001F6A9", q, c * .46f);
            }
            if (keys && cur == i) focus_(q, rad);
            hit(k, q, [this, i](const Ev& e) { cur = i, keys = false, mine_(i, e.kind == RCLICK); }, CLICK | RCLICK);
        }
    }
    void p_pairs(Rc a) {
        float w = std::min(a.w / pa.w, 118.f), hh = std::min(a.h / pa.h, 118.f), x0 = a.cx() - w * pa.w / 2, y0 = a.y + (a.h - hh * pa.h) / 2;
        for (int i = 0; i < pa.w * pa.h; ++i) {
            Rc q = Rc{x0 + i % pa.w * w, y0 + i / pa.w * hh, w, hh}.in(5);
            uint64_t k = id("mcard", i);
            float f = to(k ^ 5, pa.up(i) ? 1.f : 0.f, 24), t = std::abs(f - .5f) * 2; // turned around: narrow in the middle
            Rc n{q.cx() - q.w / 2 * std::max(.04f, t), q.y, q.w * std::max(.04f, t), q.h};
            if (f > .5f) { fill(n, 14 * th.radius, pa.got[i] ? rgb(0x59c36a, th.light ? .26f : .24f) : th.light ? rgb(0xffffff, .92f) : rgb(0xffffff, .16f)); if (t > .35f) emoji(cards_[pa.kind[i]], n, std::min(w, hh) * .44f * t); }
            else { fill(n, 14 * th.radius, mix(rgb(0xb765d6), rgb(0xe07bd0), hov(k))); if (t > .5f) glyph(0xE945, n, 22 * t, rgb(0xffffff, .55f)); }
            if (keys && cur == i) focus_(q, 14 * th.radius);
            hit(k, q, [this, i](const Ev&) { cur = i, keys = false, pair_(i); });
        }
    }
    void p_lights(Rc a) {
        float c = std::min(a.w, a.h) / 5, x0 = a.cx() - c * 2.5f, y0 = a.y;
        for (int i = 0; i < 25; ++i) {
            Rc q = Rc{x0 + i % 5 * c, y0 + i / 5 * c, c, c}.in(5);
            uint64_t k = id("mlight", i);
            float f = to(k ^ 9, li.on >> i & 1 ? 1.f : 0.f, 20);
            fill(q, 18 * th.radius, mix(th.fill, rgb(0xffcf5a, th.light ? .95f : .92f), f));
            pic(q, 80, [&](Pic& p) {
                if (f > .02f) p.glow(40, 40, 38, rgb(0xfff6cf, .75f * f));
                p.ell(40, 40, 12 + 2 * f, 12 + 2 * f, mix(fade(th.dim, .35f), rgb(0xffffff), f));
            });
            if (hot == k) stroke(q.in(1), 18 * th.radius, fade(th.accent, .6f), 1.6f);
            if (keys && cur == i) focus_(q, 18 * th.radius);
            hit(k, q, [this, i](const Ev&) { cur = i, keys = false, light_(i); });
        }
    }
};
}
static MiniWin* win = nullptr;
void MiniWin::closed() { if (g == G_SLIDE) store(); KillTimer(h, T_MINI), dead = true; if (win == this) win = nullptr; }
void minis_open(const wstring& what) {
    bool fresh = !win;
    if (!win) win = new MiniWin, win->start(600, 690, T(L"Small games", L"ألعاب صغيرة"));
    for (int i = 1; i < GAMES; ++i) if (what == games[i].id && (fresh || win->g != i)) win->pick(i);
    win->show(true), activate(win->h);
}
void minis_end() { if (win && win->g == G_SLIDE) win->store(); }

bool selftest_minis() {
    bool ok = true;
    auto row = [](std::initializer_list<int> v) { Slide q; int x = 0, n = 0; for (int e : v) { if (e) q.t[n++] = {e, x, 0}; ++x; } return q; };
    auto is = [](const Slide& q, std::initializer_list<int> v) { int x = 0; for (int e : v) { int i = q.at(x++, 0); if ((i < 0 ? 0 : q.t[i].v) != e) return false; } return true; };
    Slide q = row({2, 2, 2, 2});
    ok &= q.go(0) && is(q, {4, 4, 0, 0}) && q.score == 8; // each one only once
    q = row({4, 2, 2, 0}), ok &= q.go(0) && is(q, {4, 4, 0, 0}) && q.go(2) && is(q, {0, 0, 0, 8}) && q.score == 12;
    q = row({2, 2, 2, 0}), ok &= q.go(2) && is(q, {0, 0, 2, 4}); // the ones at the wall first
    q = row({2, 4, 0, 0}), ok &= !q.go(0) && !q.go(1) && q.go(3) && q.at(0, 3) >= 0 && q.at(1, 3) >= 0;
    for (int seed = 0; seed < 60; ++seed) { // whole rounds: nothing is lost, and stuck means stuck
        Dice d(seed);
        Slide g;
        g.add(d), g.add(d);
        for (int n = 0; n < 3000 && !g.stuck(); ++n) {
            auto sum = [&] { int s = 0; for (auto& t : g.t) s += t.v; return s; };
            int was = sum();
            if (g.go(d.of(4))) { ok &= sum() == was; int k = g.add(d); ok &= k >= 0 && (g.t[k].v == 2 || g.t[k].v == 4); }
            for (int i = 0; i < 16; ++i) for (int j = 0; j < i; ++j) ok &= !g.t[i].v || !g.t[j].v || g.t[i].x != g.t[j].x || g.t[i].y != g.t[j].y;
        }
        ok &= g.stuck();
        for (int k = 0; k < 4; ++k) { Slide c = g; ok &= !c.go(k); }
    }
    Dice d(5);
    Snake s;
    s.start(d), s.food = {6, 6};
    ok &= s.step(d) == Snake::ATE && s.score() == 1 && s.b[0] == Cell{6, 6};
    s.food = {0, 0}, s.turn(0), ok &= s.want.empty(); // not back into itself
    s.turn(1), s.turn(0), s.turn(3), ok &= s.want.size() == 2 && s.step(d) == Snake::ON && s.b[0] == Cell{6, 5} && s.step(d) == Snake::ON && s.b[0] == Cell{5, 5};
    s.b = {{5, 5}, {5, 6}, {6, 6}, {6, 5}}, s.dir = 0, s.want.clear(), s.turn(1), s.turn(2); // after its own tail is allowed
    s.b = {{5, 5}, {5, 6}, {6, 6}, {6, 5}}, s.dir = 2, s.want.clear(), ok &= s.step(d) == Snake::ON;
    s.b = {{5, 5}, {5, 6}, {6, 6}, {6, 5}, {6, 4}}, s.dir = 2, ok &= s.step(d) == Snake::HIT_;
    s.b = {{0, 0}, {1, 0}}, s.dir = 0, ok &= s.step(d) == Snake::HIT_;
    s.b.clear();
    for (int i = 1; i < Snake::W * Snake::H; ++i) { int y = i / Snake::W, x = i % Snake::W; s.b.push_back({y % 2 ? Snake::W - 1 - x : x, y}); }
    s.dir = 0, s.want.clear(), s.food = {0, 0}, ok &= s.step(d) == Snake::FULL;
    for (int seed = 0; seed < 200; ++seed) {
        Dice e(seed);
        Mines m;
        seed % 2 ? m.start(9, 9, 10) : m.start(14, 14, 32);
        int first = e.of(m.w * m.h);
        m.mark(first), m.press(first, e), ok &= m.state == 0, m.mark(first), m.press(first, e); // under a flag nothing opens
        ok &= (m.state == 1 || m.state == 2) && std::count(m.mine.begin(), m.mine.end(), 1) == m.n && !m.near_(first) && std::count(m.open.begin(), m.open.end(), 1) >= 4;
        for (int i = 0; i < m.w * m.h; ++i) if (m.open[i] && !m.near_(i)) m.around(i, [&](int j) { ok &= m.open[j] != 0; });
        Mines lost = m;
        for (int i = 0; i < m.w * m.h; ++i) if (!m.mine[i] && !m.open[i]) m.press(i, e);
        ok &= m.state == 2;
        if (lost.state == 1) { for (int i = 0; i < lost.w * lost.h; ++i) if (lost.mine[i]) lost.flag[i] = 1; for (int n = 0; n < 40; ++n) for (int i = 0; i < lost.w * lost.h; ++i) if (lost.open[i]) lost.press(i, e); ok &= lost.state < 3; int b = (int)(std::find(lost.mine.begin(), lost.mine.end(), 1) - lost.mine.begin()); if (lost.state == 1) lost.mark(b), lost.press(b, e), ok &= lost.state == 3; }
        Pairs p;
        seed % 2 ? p.start(4, 4, e) : p.start(6, 5, e);
        std::map<int, int> c;
        for (int k : p.kind) ++c[k];
        for (auto& [k, n] : c) ok &= n == 2 && k < 16;
        int a = 0, b = 1, z = 1;
        while (p.kind[b] == p.kind[a]) ++b;
        ok &= p.press(a) == 1 && p.press(a) == 0 && p.press(b) == 3 && p.up(a) && p.up(b);
        while (p.kind[z] != p.kind[0]) ++z;
        ok &= p.press(0) == 1 && !p.up(b) && p.press(z) == 2 && p.moves == 2;
        for (int i = 0; i < p.w * p.h; ++i) for (int j = 0; j < i; ++j) if (!p.got[i] && p.kind[i] == p.kind[j]) p.press(i), p.press(j);
        ok &= p.done();
    }
    for (int n = 0; n < 4; ++n) ok &= Lights::all(Lights::quiet(n)) == 0 && (!n || std::popcount(Lights::quiet(n)) == 12 || std::popcount(Lights::quiet(n)) == 16);
    std::map<uint32_t, int> seen;
    SYSTEMTIME day{2026, 1, 0, 1, 12};
    for (int i = 0; i < 800; ++i, day = day_plus(day, 1)) {
        Lights l, m;
        l.start(day_stamp(day)), m.start(day_stamp(day));
        ok &= l.on == m.on && l.on && l.best > 5 && l.best < 10, ++seen[l.on];
        l.press(7), l.press(7), ok &= l.on == l.first && l.moves == 2;
    }
    ok &= seen.size() > 795; // hardly a day comes twice
    return ok;
}
#ifdef BARQ_PROF
void test_minis(int n) { // 1 solves the lights but one, 2 a full 2048, 3 the mines but for the flags, 4 lose the keyboard, 5 all pairs but one
    if (!win) return;
    if (n == 1) win->li.on = win->li.first = Lights::cross(12);
    if (n == 2) { win->sl = {}; for (int i = 0; i < 12; ++i) win->sl.t[i] = {2 << i, i % 4, i / 4}, win->set_to(id("tx", i), (float)(i % 4)), win->set_to(id("ty", i), (float)(i / 4)); win->sl.score = 30212; }
    if (n == 3) { win->mi.press(win->mi.w * 2 + 3, win->dice); for (int i = 0, k = 0; i < win->mi.w * win->mi.h && k < 4; ++i) if (win->mi.mine[i]) win->mi.flag[i] = 1, ++k; win->need(); }
    if (n == 4) SendMessageW(win->h, WM_ACTIVATE, WA_INACTIVE, 0);
    if (n == 5) { auto& p = win->pa; for (int i = 0; i < (int)p.kind.size(); ++i) p.got[i] = p.kind[i] != p.kind[0] && i % 5 != 0; for (int i = 0; i < (int)p.kind.size(); ++i) for (int j = 0; j < i; ++j) if (p.kind[i] == p.kind[j]) p.got[i] = p.got[j] = p.got[i] && p.got[j]; }
    if (n == 6) { auto& s = win->sn; s.b.clear(); for (int i = 0; i < 9; ++i) s.b.push_back({9 - i, 6}); for (int i = 0; i < 5; ++i) s.b.push_back({1, 7 + i}); for (int i = 0; i < 6; ++i) s.b.push_back({2 + i, 11}); s.food = {13, 6}; }
    win->touch();
}
#endif
