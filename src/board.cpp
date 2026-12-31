// A quick whiteboard (barq:board): a calm page to draw on with a pen, a marker, lines, arrows, boxes and text. Several pages, kept in
// one small file as strokes, not as pictures. An ordinary window with one picture of its own; only what changed is painted, and once it
// is closed nothing of it stays in memory.
#include "filewin.h"
#include <commdlg.h>

enum { ARROW, BOX, PEN, MARKER, LINE, TEXT_, ERASER, TOOLS }; // the first three as in shot.cpp
struct Dot { float x, y, p; };                                // p: how hard the pen is pressed, 1 without one
struct Stroke {
    int kind = PEN, col = 0;                                  // 0: black on a light page, white on a dark one
    float w = 4;                                              // of a text: how high
    vector<Dot> d;
    wstring t;
    Rc size;                                                  // of a text, measured once
};
using Strokes = vector<std::shared_ptr<Stroke>>;
namespace { struct Page { Strokes s; bool dark = false, grid = false; vector<Strokes> undo, redo; }; }
static const float PW = 1920, PH = 1080;                      // the page; always all of it is seen, whatever the window is like
static const size_t MOST_PAGES = 30, MOST_STROKES = 5000, MOST_DOTS = 20000;
static const unsigned colours[] = {0, 0xf0453a, 0xf59e0b, 0x22a35a, 0x2f7df6, 0x9b51e0};
static Col paper(bool dark) { return dark ? rgb(0x1b1d22) : rgb(0xfaf9f5); }
static Col ink_col(int c, bool dark) { return c ? mix(rgb(colours[c]), rgb(0xffffff), dark ? .18f : 0) : dark ? rgb(0xf1f1ee) : rgb(0x1f2126); }

// ================================================================ strokes
static bool right_(const wstring& t) { for (wchar_t c : t) { if (c >= 0x590 && c < 0x900) return true; if (iswalpha(c)) return false; } return false; }
static Type type_of(const Stroke& s, Col c) { Type y{L"Segoe UI", s.w, 450, c, LEFT}; y.rtl = right_(s.t); if (y.rtl) y.align = RIGHT; return y; }
static float text_w(const Stroke& s) { float w = 0; for (auto& l : split(s.t, L'\n')) w = std::max(w, type_w(l, type_of(s, {}))); return w; }
static void measure(Stroke& s) {
    float w = text_w(s), h = std::count(s.t.begin(), s.t.end(), L'\n') + 1.f;
    bool r = right_(s.t);
    s.size = {r ? -w : 0, 0, w, h * s.w * 1.35f};
}
static Rc box_of(const Stroke& s) { // in the units of the page
    if (s.d.empty()) return {};
    if (s.kind == TEXT_) return Rc{s.d[0].x + s.size.x, s.d[0].y, s.size.w, s.size.h}.in(-s.w * .5f, -s.w * .3f);
    float a = 1e9f, b = 1e9f, c = -1e9f, e = -1e9f;
    for (auto& q : s.d) a = std::min(a, q.x), b = std::min(b, q.y), c = std::max(c, q.x), e = std::max(e, q.y);
    float m = s.kind == ARROW ? s.w * 6 + 14 : s.w + 3; // the curve may swing a little beyond its points
    return Rc{a, b, c - a, e - b}.in(-m);
}
static bool touches(const Rc& a, const Rc& b) { return a.x < b.r() && b.x < a.r() && a.y < b.b() && b.y < a.b(); }
static float away(Dot a, Dot b, float x, float y) { // of a point from this piece
    float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy, t = l > 0 ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / l, 0.f, 1.f) : 0;
    return std::hypot(a.x + dx * t - x, a.y + dy * t - y);
}
static bool near_(const Stroke& s, float x, float y, float d) {
    if (s.d.empty() || !box_of(s).in(-d).has(x, y)) return false;
    if (s.kind == TEXT_) return true;
    d += s.w / 2;
    if (s.kind == BOX) { Dot a = s.d[0], c = s.d.back(), b{c.x, a.y, 1}, e{a.x, c.y, 1}; return away(a, b, x, y) <= d || away(b, c, x, y) <= d || away(c, e, x, y) <= d || away(e, a, x, y) <= d; }
    if (s.d.size() == 1) return away(s.d[0], s.d[0], x, y) <= d;
    for (size_t i = 1; i < s.d.size(); ++i) if (away(s.d[i - 1], s.d[i], x, y) <= d) return true;
    return false;
}
static void thin(vector<Dot>& d, float eps) { // points that say nothing are left out
    if (d.size() < 3) return;
    vector<char> keep(d.size(), 0);
    keep.front() = keep.back() = 1;
    vector<std::pair<size_t, size_t>> todo{{0, d.size() - 1}};
    while (!todo.empty()) {
        auto [a, b] = todo.back();
        todo.pop_back();
        float far_ = 0;
        size_t at = 0;
        for (size_t i = a + 1; i < b; ++i) {
            float t = (float)(i - a) / (b - a), v = std::max(away(d[a], d[b], d[i].x, d[i].y), std::abs(d[a].p + (d[b].p - d[a].p) * t - d[i].p) * 6);
            if (v > far_) far_ = v, at = i;
        }
        if (far_ > eps) keep[at] = 1, todo.push_back({a, at}), todo.push_back({at, b});
    }
    size_t n = 0;
    for (size_t i = 0; i < d.size(); ++i) if (keep[i]) d[n++] = d[i];
    d.resize(n);
}
static void draw(Pic& p, const Stroke& s, bool dark, int caret = -1) {
    if (s.d.empty()) return;
    Col c = ink_col(s.col, dark);
    vector<P2> v;
    if (s.kind == TEXT_) {
        Type y = type_of(s, c);
        float at = s.d[0].y + s.w;
        for (auto& l : split(s.t, L'\n')) {
            float w = l.empty() ? 0 : type_w(l, y);
            type_at(p, l, s.d[0].x, at, y);
            at += s.w * 1.35f;
            if (caret >= 0) { v = {{s.d[0].x + (y.rtl ? -w - s.w * .12f : w + s.w * .12f), at - s.w * 2.2f}, {0, at - s.w * 1.1f}}, v[1].x = v[0].x; }
        }
        if (caret >= 0 && v.size() == 2) p.line(v[0].x, v[0].y, v[1].x, v[1].y, 2, rgb(0x2f7df6));
        return;
    }
    if (s.kind == LINE || s.kind == ARROW || s.kind == BOX) {
        P2 a{s.d[0].x, s.d[0].y}, b{s.d.back().x, s.d.back().y};
        if (s.kind == LINE) p.line(a.x, a.y, b.x, b.y, s.w, c); else mark_draw(p, s.kind, {a, b}, c, s.w);
        return;
    }
    if (s.kind == MARKER) c.a = dark ? .38f : .42f;
    bool even = std::all_of(s.d.begin(), s.d.end(), [&](auto& q) { return std::abs(q.p - s.d[0].p) < .02f; });
    if (s.d.size() == 1) return p.ell(s.d[0].x, s.d[0].y, s.w * s.d[0].p / 2, s.w * s.d[0].p / 2, c);
    if (even || s.kind == MARKER) {
        for (auto& q : s.d) v.push_back({q.x, q.y});
        return p.curve(v, s.w * (s.kind == MARKER ? 1 : s.d[0].p), c, true);
    }
    const int n = (int)s.d.size(); // a pen that is pressed: small pieces, each as wide as it was there
    auto at = [&](int i) { return s.d[std::clamp(i, 0, n - 1)]; };
    Dot was = s.d[0];
    for (int i = 0; i + 1 < n; ++i) {
        Dot a = at(i - 1), b = at(i), e = at(i + 1), f = at(i + 2);
        int parts = std::clamp((int)(std::hypot(e.x - b.x, e.y - b.y) / 4), 1, 12);
        for (int k = 1; k <= parts; ++k) {
            float t = (float)k / parts, t2 = t * t, t3 = t2 * t;
            auto mid = [&](float a, float b, float c, float d) { return .5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3); };
            Dot q{mid(a.x, b.x, e.x, f.x), mid(a.y, b.y, e.y, f.y), b.p + (e.p - b.p) * t};
            p.line(was.x, was.y, q.x, q.y, std::max(.6f, s.w * (was.p + q.p) / 2), c), was = q;
        }
    }
}
static void back_(Pic& p, Rc q, bool dark, bool grid) { // the page itself, this part of it
    p.rect(q, paper(dark));
    if (!grid) return;
    Col c = dark ? rgb(0xffffff, .075f) : rgb(0x1a2b50, .10f);
    const float G = 40;
    for (float x = std::floor(q.x / G) * G; x < q.r(); x += G) p.rect({x, q.y, 1.2f, q.h}, c);
    for (float y = std::floor(q.y / G) * G; y < q.b(); y += G) p.rect({q.x, y, q.w, 1.2f}, c);
}

// ================================================================ the file
static const char* HEAD = "barq board 1\n";
static string board_write(const vector<Page>& v, int at) { // "p 0 4 100 200 9 ...": a stroke, its colour, how wide, the first point, then only the steps, in quarters
    string o = HEAD + ("at " + std::to_string(at)) + "\n";
    char b[96];
    for (auto& p : v) {
        o += "page " + std::to_string((p.dark ? 1 : 0) + (p.grid ? 2 : 0)) + "\n";
        for (auto& s : p.s) {
            sprintf_s(b, "%d %d %.2f", s->kind, s->col, s->w), o += b;
            int x = 0, y = 0;
            for (auto& d : s->d) {
                int nx = (int)std::lround(d.x * 4), ny = (int)std::lround(d.y * 4);
                sprintf_s(b, " %d %d %d", nx - x, ny - y, (int)std::lround(d.p * 50)), o += b, x = nx, y = ny;
            }
            if (s->kind == TEXT_) { o += " |"; wstring t = s->t; for (auto& c : t) if (c == L'\n') c = 0x2028; o += utf8(t); }
            o += "\n";
        }
    }
    return o;
}
static vector<Page> board_read(const string& b, int& at) { // what is broken is left out
    vector<Page> v;
    at = 0;
    if (b.rfind(HEAD, 0) || b.size() > (32 << 20)) return v;
    for (size_t i = strlen(HEAD); i < b.size();) {
        size_t e = std::min(b.find('\n', i), b.size());
        string l = b.substr(i, e - i);
        i = e + 1;
        if (l.rfind("at ", 0) == 0) { at = atoi(l.c_str() + 3); continue; }
        if (l.rfind("page ", 0) == 0) { if (v.size() >= MOST_PAGES) break; v.push_back({}); int f = atoi(l.c_str() + 5); v.back().dark = f & 1, v.back().grid = (f & 2) != 0; continue; }
        if (v.empty() || v.back().s.size() >= MOST_STROKES) continue;
        auto s = std::make_shared<Stroke>();
        if (size_t t = l.find('|'); t != string::npos) { s->t = wide(l.substr(t + 1)).substr(0, 2000), l.resize(t); for (auto& c : s->t) if (c == 0x2028) c = L'\n'; }
        const char* p = l.c_str();
        char* q;
        s->kind = strtol(p, &q, 10); if (q == p) continue; p = q;
        s->col = strtol(p, &q, 10); if (q == p) continue; p = q;
        s->w = strtof(p, &q); if (q == p) continue; p = q;
        long long x = 0, y = 0;
        while (s->d.size() < MOST_DOTS) {
            long k[3];
            int n = 0;
            for (; n < 3; ++n) { k[n] = strtol(p, &q, 10); if (q == p) break; p = q; }
            if (n < 3) break;
            x += k[0], y += k[1];
            if (std::abs(x) > 80000 || std::abs(y) > 80000) { s->d.clear(); break; }
            s->d.push_back({x / 4.f, y / 4.f, std::clamp(k[2] / 50.f, .02f, 2.f)});
        }
        if (s->kind < 0 || s->kind >= ERASER || s->col < 0 || s->col >= (int)std::size(colours) || !(s->w >= .5f && s->w <= 200) || s->d.empty() || (s->kind == TEXT_ && s->t.empty()) || (s->d.size() < 2 && (s->kind == LINE || s->kind == ARROW || s->kind == BOX))) continue;
        v.back().s.push_back(s);
    }
    at = std::clamp(at, 0, std::max(0, (int)v.size() - 1));
    return v;
}
static wstring file_() { return data_dir() + L"\\board.txt"; }

// ================================================================ the window
struct BoardBar;
static void CALLBACK save_timer(HWND, UINT, UINT_PTR, DWORD);
struct Board {
    HWND h = nullptr;
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    uint32_t* px = nullptr;
    int w = 0, hh = 0, tool = PEN, col = 0, size = 1, at = 0;
    float f = 1, ox = 0, oy = 0; // a unit of the page in pixels, and where it begins
    bool full = false, drawing = false, wiping = false, wiped = false, dirty = false, sure = false;
    UINT32 finger = 0;           // the pen or finger that draws
    WINDOWPLACEMENT was{sizeof was};
    vector<Page> pages;
    Stroke now;
    std::shared_ptr<Stroke> typing; // a text that is being written; it is in the page already
    BoardBar* bar = nullptr;

    Page& page() { return pages[at]; }
    float width(int t) const { float q = size == 0 ? 3.f : size == 1 ? 5.5f : 10.f; return t == MARKER ? q * 3.6f : t == TEXT_ ? (size == 0 ? 24.f : size == 1 ? 38.f : 64.f) : q; }
    P2 unit(float x, float y) const { return {(x - ox) / f, (y - oy) / f}; }
    void layout() {
        RECT r;
        GetClientRect(h, &r);
        int nw = r.right, nh = r.bottom;
        if (nw < 1 || nh < 1 || (nw == w && nh == hh)) return;
        w = nw, hh = nh, f = std::min(w / PW, hh / PH), ox = (w - PW * f) / 2, oy = (hh - PH * f) / 2;
        if (dc) DeleteDC(dc);
        if (bmp) DeleteObject(bmp);
        BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -hh, 1, 32, BI_RGB}};
        dc = CreateCompatibleDC(nullptr), px = nullptr, bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&px, nullptr, 0);
        if (bmp) SelectObject(dc, bmp), redraw(RECT{0, 0, w, hh});
        place_bar();
    }
    void place_bar();
    void redraw(RECT q) { // this part of it anew
        RECT all{0, 0, w, hh}, c;
        if (!bmp || !IntersectRect(&c, &q, &all)) return;
        auto& pg = page();
        const int cw = c.right - c.left, ch = c.bottom - c.top;
        PROF("board");
        auto v = pic_pixels(cw, ch, [&](Pic& p) {
            p.push(ox - c.left, oy - c.top, f, f);
            Rc u{(c.left - ox) / f, (c.top - oy) / f, cw / f, ch / f};
            back_(p, u.in(-1), pg.dark, pg.grid);
            for (auto& s : pg.s) if (touches(box_of(*s), u)) draw(p, *s, pg.dark, s == typing ? 1 : -1);
            if (drawing) draw(p, now, pg.dark);
            p.pop();
        });
        GdiFlush();
        for (int y = 0; y < ch; ++y) memcpy(px + (size_t)(c.top + y) * w + c.left, v.data() + (size_t)y * cw, (size_t)cw * 4);
        InvalidateRect(h, &c, FALSE);
    }
    void redraw(const Rc& u) { redraw(RECT{(int)std::floor(u.x * f + ox) - 2, (int)std::floor(u.y * f + oy) - 2, (int)std::ceil(u.r() * f + ox) + 2, (int)std::ceil(u.b() * f + oy) + 2}); }
    void redraw_all() { redraw(RECT{0, 0, w, hh}), touch(); }
    void touch();
    void changed() { dirty = true, SetTimer(host, 344, 4000, save_timer), touch(); }
    void save() { KillTimer(host, 344); if (dirty) dirty = false, write_file(file_(), board_write(pages, at)); }
    void before() { auto& p = page(); p.undo.push_back(p.s), p.redo.clear(); if (p.undo.size() > 60) p.undo.erase(p.undo.begin()); }
    void back(bool again) {
        end_text();
        auto &p = page(), &q = p;
        auto &from = again ? q.redo : q.undo, &to = again ? q.undo : q.redo;
        if (from.empty() || drawing) return;
        to.push_back(p.s), p.s = from.back(), from.pop_back(), redraw_all(), changed();
    }
    void clear() { end_text(); if (page().s.empty()) return; before(), page().s.clear(), redraw_all(), changed(); }
    void go(int i) { // the one after the last is a new one, if there is something on the last
        end_text(), sure = false;
        if (i >= (int)pages.size() && pages.size() < MOST_PAGES) { Page p; p.dark = page().dark, p.grid = page().grid, pages.push_back(p); }
        i = std::clamp(i, 0, (int)pages.size() - 1);
        if (i != at) at = i, redraw_all(), changed();
    }
    void drop() {
        if (!sure && !page().s.empty()) { sure = true; return touch(); }
        end_text(), sure = false, pages.erase(pages.begin() + at);
        if (pages.empty()) pages.push_back({});
        at = std::min(at, (int)pages.size() - 1), redraw_all(), changed();
    }
    void keep() { cfg.keep("board.look", fmt(L"%d,%d,%d", tool, col, size)); }
    void set_tool(int t) { end_text(), tool = t, keep(), touch(); }

    void down(float x, float y, float p, bool rub, bool shift) {
        P2 u = unit(x, y);
        sure = false;
        if (tool == ERASER || rub) { end_text(), wiping = true, wiped = false; return wipe(u); }
        if (tool == TEXT_) return begin_text(u);
        if (page().s.size() >= MOST_STROKES) return;
        now = {tool, col, width(tool), {{u.x, u.y, tool == MARKER ? 1 : p}}}, drawing = true, redraw(box_of(now)), (void)shift;
    }
    void move(float x, float y, float p, bool shift) {
        P2 u = unit(x, y);
        if (wiping) return wipe(u);
        if (!drawing) return;
        if (now.kind == PEN || (now.kind == MARKER && !shift)) {
            Dot e = now.d.back();
            if (now.kind == MARKER) p = 1;
            if (std::hypot(e.x - u.x, e.y - u.y) < 1.6f || now.d.size() >= MOST_DOTS) return;
            now.d.push_back({u.x, u.y, e.p + (p - e.p) * .5f});
            Stroke tail = now; // only the end of the line looks different now
            if (now.kind == PEN && tail.d.size() > 5) tail.d.erase(tail.d.begin(), tail.d.end() - 5);
            return redraw(box_of(tail).in(-now.w));
        }
        Rc a = box_of(now);
        P2 o{now.d[0].x, now.d[0].y};
        if (shift) { // a square, or one of eight directions
            float dx = u.x - o.x, dy = u.y - o.y, len = std::hypot(dx, dy), an = std::round(std::atan2(dy, dx) / .7853982f) * .7853982f, n = std::max(std::abs(dx), std::abs(dy));
            u = now.kind == BOX ? P2{o.x + (dx < 0 ? -n : n), o.y + (dy < 0 ? -n : n)} : P2{o.x + len * std::cos(an), o.y + len * std::sin(an)};
        }
        now.d.resize(1), now.d.push_back({u.x, u.y, 1});
        Rc b = box_of(now);
        float l = std::min(a.x, b.x), t = std::min(a.y, b.y);
        redraw(Rc{l, t, std::max(a.r(), b.r()) - l, std::max(a.b(), b.b()) - t});
    }
    void up() {
        bool did = drawing;
        drawing = wiping = false;
        if (!did) return;
        Rc b = box_of(now);
        bool form = now.kind == LINE || now.kind == ARROW || now.kind == BOX;
        if (!form || (now.d.size() > 1 && std::hypot(now.d[0].x - now.d.back().x, now.d[0].y - now.d.back().y) > 5)) {
            thin(now.d, .35f), now.d.shrink_to_fit();
            before(), page().s.push_back(std::make_shared<Stroke>(now)), changed();
        }
        now = {}, redraw(b);
    }
    void wipe(P2 u) {
        auto& s = page().s;
        for (size_t i = s.size(); i-- > 0;) if (near_(*s[i], u.x, u.y, 9)) {
            if (!wiped) before(), wiped = true;
            Rc b = box_of(*s[i]);
            s.erase(s.begin() + i), redraw(b), changed();
        }
    }
    void begin_text(P2 u) { // on a text: goes on with that one
        end_text();
        auto& s = page().s;
        for (size_t i = s.size(); i-- > 0;) if (s[i]->kind == TEXT_ && box_of(*s[i]).has(u.x, u.y)) {
            before(), typing = s[i] = std::make_shared<Stroke>(*s[i]); // the one from before stays as it was, for undo
            return redraw(box_of(*typing));
        }
        before();
        float th_ = width(TEXT_);
        s.push_back(typing = std::make_shared<Stroke>(Stroke{TEXT_, col, th_, {{u.x, u.y - th_ * .7f, 1}}, L""}));
        measure(*typing), redraw(box_of(*typing)), touch();
    }
    void type(const wstring& t) {
        if (!typing) return;
        Rc a = box_of(*typing);
        for (wchar_t c : t) {
            if (c == 8) { if (!typing->t.empty()) { bool pair = typing->t.size() > 1 && typing->t.back() >= 0xDC00 && typing->t.back() < 0xE000; typing->t.resize(typing->t.size() - (pair ? 2 : 1)); } }
            else if (c == L'\r') c = L'\n', typing->t += c;
            else if (c == 127) while (!typing->t.empty()) { wchar_t l = typing->t.back(); typing->t.pop_back(); if (l == L' ') break; } // Ctrl+Backspace
            else if ((c >= 32 || c == L'\n') && typing->t.size() < 2000) typing->t += c;
        }
        measure(*typing);
        Rc b = box_of(*typing);
        float l = std::min(a.x, b.x), y = std::min(a.y, b.y);
        redraw(Rc{l, y, std::max(a.r(), b.r()) - l, std::max(a.b(), b.b()) - y}), changed();
    }
    void end_text() {
        if (!typing) return;
        auto t = std::move(typing);
        typing = nullptr;
        Rc b = box_of(*t);
        auto& p = page();
        if (trim(t->t).empty()) { std::erase(p.s, t); if (!p.undo.empty() && p.undo.back() == p.s) p.undo.pop_back(); } // nothing was written
        redraw(b), changed();
    }
    vector<uint32_t> picture(int& pw, int& ph) { // the page, and what was drawn beyond it on a wider window
        float k = 1.5f;
        Rc a{0, 0, PW, PH};
        for (auto& s : page().s) { Rc b = box_of(*s); float r = std::max(a.r(), b.r()), d = std::max(a.b(), b.b()); a.x = std::min(a.x, b.x), a.y = std::min(a.y, b.y), a.w = r - a.x, a.h = d - a.y; }
        k = std::min(k, 6000 / std::max(a.w, a.h));
        pw = (int)(a.w * k), ph = (int)(a.h * k);
        auto v = pic_pixels(pw, ph, [&](Pic& p) { p.push(-a.x * k, -a.y * k, k, k), back_(p, a, page().dark, page().grid); for (auto& s : page().s) draw(p, *s, page().dark); p.pop(); });
        for (auto& c : v) c |= 0xff000000;
        return v;
    }
    void export_(bool file) {
        end_text();
        int pw, ph;
        auto v = picture(pw, ph);
        wstring f_ = file ? shot_name(L"png") : L"";
        bg([v = std::move(v), pw, ph, f_] {
            string png = png_bytes(v, pw, ph);
            bool ok = !f_.empty() && !png.empty() && write_file(f_, png);
            ui([v, pw, ph, png, f_, ok] {
                if (f_.empty()) { bool c = picture_copy(v, pw, ph, png); note_say({L"", 0xE8C8, c ? T(L"The page is copied", L"انتسخت الصفحة") : T(L"The clipboard is busy", L"الحافظة مشغولة"), L"", {0, 0, 0, 0}, true}, 3000, true); }
                else note_say({L"", (wchar_t)(ok ? 0xE74E : 0xE783), ok ? T(L"The page is saved", L"انحفظت الصفحة") : T(L"That folder can not be written to", L"ما قدرت أحفظ بهالمجلد"), ok ? ltr(name_of(f_)) : L"", {0, 0, 0, 0}, true, [f_, ok] { if (ok) run(L"explorer.exe", L"/select,\"" + f_ + L"\""); }}, 5000, true);
            });
        });
    }
    void screen(bool on) { // all of the screen, or a window
        if (on == full) return;
        full = on, cfg.keep("board.full", on ? L"1" : L"0");
        LONG st = GetWindowLongW(h, GWL_STYLE);
        if (on) {
            GetWindowPlacement(h, &was);
            MONITORINFO mi{sizeof mi};
            GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
            SetWindowLongW(h, GWL_STYLE, (st & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
            SetWindowPos(h, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
        } else {
            SetWindowLongW(h, GWL_STYLE, (st & ~WS_POPUP) | WS_OVERLAPPEDWINDOW);
            SetWindowPlacement(h, &was), SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        }
        touch();
    }
    ~Board() { if (dc) DeleteDC(dc); if (bmp) DeleteObject(bmp); }
};
static Board* board = nullptr;
static void CALLBACK save_timer(HWND h, UINT, UINT_PTR t, DWORD) { KillTimer(h, t); if (board) board->save(); }
static void board_close();

struct BoardBar : Surface {
    static constexpr float BH = 48, E = 12, BW = 7 * 37 + 6 * 26 + 3 * 28 + 3 * 37 + 2 * 37 + (3 * 32 + 58) + 4 * 37 + 6 * 11 + 14;
    BoardBar() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override {
        Rc r{E, E, BW, BH};
        shadow(r, 16 * th.radius, E, .16f), glass(r, 16 * th.radius, .8f);
        hit(id("bdback"), r, [](const Ev&) {});
        if (!board) return;
        auto& b = *board;
        const bool dark = b.page().dark;
        float x = r.x + 7, y = r.y + 6;
        static const int order[] = {PEN, MARKER, LINE, ARROW, BOX, TEXT_, ERASER};
        const wchar_t* tip[] = {T(L"Arrow  4", L"سهم  4"), T(L"Box  5", L"مربع  5"), T(L"Pen  1", L"قلم  1"), T(L"Marker  2", L"قلم فسفوري  2"), T(L"Straight line  3", L"خط مستقيم  3"), T(L"Text  6", L"نص  6"), T(L"Eraser  7", L"ممحاة  7")};
        for (int i : order) {
            Rc c{x, y, 36, 36};
            uint64_t q = id("bdtool", i);
            float o = to(q, b.tool == i ? 1.f : 0.f, 24), cx = c.cx(), cy = c.cy();
            fill(c, 10 * th.radius, mix(fade(th.fill2, hov(q)), th.accent, o));
            Col t = mix(th.text, th.on_accent, o);
            if (i == ARROW) line(cx - 7, cy + 7, cx + 6, cy - 6, t, 2), line(cx - 2, cy - 7, cx + 7, cy - 7, t, 2), line(cx + 7, cy - 7, cx + 7, cy + 2, t, 2);
            else if (i == LINE) line(cx - 7, cy + 7, cx + 7, cy - 7, t, 2);
            else if (i == BOX) stroke({cx - 8, cy - 7, 16, 14}, 3, t, 2);
            else glyph(i == PEN ? 0xED63 : i == MARKER ? 0xE7E6 : i == ERASER ? 0xE75C : 0xE8D2, c, 16, t);
            hit(q, c, [i](const Ev&) { if (board) board->set_tool(i); }, CLICK, tip[i]), x += 37;
        }
        auto gap = [&] { x += 5, line(x, y + 8, x, y + 28, th.line), x += 6; };
        gap();
        for (int i = 0; i < 6; ++i, x += 26) {
            Rc c{x + 3, y + 8, 20, 20};
            uint64_t q = id("bdcol", i);
            fill(c.in(-1.5f * hov(q)), 12, ink_col(i, dark)), stroke(c.in(-1.5f * hov(q)), 12, th.line, 1);
            if (b.col == i) stroke(c.in(-3.5f), 14, th.text, 2);
            hit(q, {x, y, 26, 36}, [i](const Ev&) { if (board) { board->col = i; if (board->typing) board->typing->col = i, board->redraw(box_of(*board->typing)); else if (board->tool == ERASER) board->tool = PEN; board->keep(), board->touch(); } });
        }
        gap();
        for (int i = 0; i < 3; ++i, x += 28) {
            Rc c{x, y + 4, 28, 28};
            uint64_t q = id("bdsize", i);
            float d = 5 + i * 4.f;
            fill(c, 9 * th.radius, b.size == i ? th.fill2 : fade(th.fill2, hov(q) * .6f)), fill({c.cx() - d / 2, c.cy() - d / 2, d, d}, d / 2, b.size == i ? th.text : th.dim);
            hit(q, c, [i](const Ev&) { if (board) board->size = i, board->keep(), board->touch(); }, CLICK, i == 0 ? T(L"Thin", L"رفيع") : i == 1 ? T(L"Medium", L"وسط") : T(L"Thick", L"عريض"));
        }
        gap();
        auto ib = [&](const char* k, wchar_t g, std::function<void()> f, const wchar_t* t, float z = 15) { iconbtn(id(k), {x, y, 36, 36}, g, std::move(f), t, z), x += 37; };
        ib("bdundo", 0xE7A7, [] { if (board) board->back(false); }, T(L"Undo  Ctrl+Z", L"تراجع  Ctrl+Z"));
        ib("bdredo", 0xE7A6, [] { if (board) board->back(true); }, T(L"Redo  Ctrl+Y", L"إعادة  Ctrl+Y"));
        ib("bdclr", 0xED62, [] { if (board) board->clear(); }, T(L"Empty this page  Del", L"فضّي هالصفحة  Del"));
        gap();
        ib("bddark", dark ? 0xE706 : 0xE708, [] { if (board) board->page().dark = !board->page().dark, board->redraw_all(), board->changed(); }, dark ? T(L"A light page", L"صفحة فاتحة") : T(L"A dark page", L"صفحة غامقة"));
        {
            Rc c{x, y, 36, 36};
            uint64_t q = id("bdgrid");
            bool on = b.page().grid;
            fill(c, 10 * th.radius, on ? th.fill2 : fade(th.fill2, hov(q)));
            for (int i = -1; i <= 1; ++i) line(c.cx() - 8, c.cy() + i * 5.f, c.cx() + 8, c.cy() + i * 5.f, on ? th.text : th.dim, 1.2f), line(c.cx() + i * 5.f, c.cy() - 8, c.cx() + i * 5.f, c.cy() + 8, on ? th.text : th.dim, 1.2f);
            hit(q, c, [](const Ev&) { if (board) board->page().grid = !board->page().grid, board->redraw_all(), board->changed(); }, CLICK, T(L"Squares", L"مربعات")), x += 37;
        }
        gap();
        const int n = (int)b.pages.size();
        bool last = b.at + 1 >= n;
        iconbtn(id("bdprev"), {x, y + 2, 32, 32}, rtl ? 0xE76C : 0xE76B, [] { if (board) board->go(board->at - 1); }, T(L"The page before  PgUp", L"الصفحة اللي قبل  PgUp"), 12), x += 32;
        text(fmt(L"\u200E%d / %d", b.at + 1, n), {x, y, 58, 35}, 13, th.text, CENTER, 650), x += 58;
        iconbtn(id("bdnext"), {x, y + 2, 32, 32}, last ? 0xE710 : rtl ? 0xE76B : 0xE76C, [] { if (board) board->go(board->at + 1); }, last ? T(L"A new page  PgDn", L"صفحة جديدة  PgDn") : T(L"The next page  PgDn", L"الصفحة الجاية  PgDn"), 12), x += 32;
        if (b.sure) fill({x, y + 2, 32, 32}, 9 * th.radius, rgb(0xe5484d));
        iconbtn(id("bddrop"), {x, y + 2, 32, 32}, 0xE74D, [] { if (board) board->drop(); }, b.sure ? T(L"Really? Once more", L"أكيد؟ كمان مرة") : T(L"Throw this page away", L"ارمي هالصفحة"), 13), x += 32;
        gap();
        ib("bdcopy", 0xE8C8, [] { if (board) board->export_(false); }, T(L"Copy as a picture  Ctrl+C", L"انسخها كصورة  Ctrl+C"));
        ib("bdsave", 0xE74E, [] { if (board) board->export_(true); }, T(L"Save as PNG  Ctrl+S", L"احفظها PNG  Ctrl+S"));
        ib("bdfull", b.full ? 0xE73F : 0xE740, [] { if (board) board->screen(!board->full); }, b.full ? T(L"As a window  F11", L"كنافذة  F11") : T(L"The whole screen  F11", L"كل الشاشة  F11"), 14);
        ib("bdclose", 0xE711, [] { board_close(); }, T(L"Close; it is all kept  Esc", L"سكّر، وكل إشي محفوظ  Esc"), 12);
    }
};
void Board::touch() { if (bar) bar->touch(); }
void Board::place_bar() {
    if (!bar || !h) return;
    RECT r;
    GetClientRect(h, &r);
    POINT o{};
    ClientToScreen(h, &o);
    HMONITOR m = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    float all_ = BoardBar::BW + 2 * BoardBar::E;
    bar->mon = m, bar->s = std::max(.4f, std::min(dpi_of(m), r.right / all_));
    int bw = (int)(all_ * bar->s), bh = (int)((BoardBar::BH + 2 * BoardBar::E) * bar->s);
    bar->place(o.x + (r.right - bw) / 2, o.y + r.bottom - bh - (int)(6 * bar->s), bw, bh), bar->touch();
}
static void board_close() {
    if (!board) return;
    Board* b = board;
    b->end_text(), b->save();
    WINDOWPLACEMENT p{sizeof p};
    if (!b->full && GetWindowPlacement(b->h, &p)) b->was = p;
    RECT q = b->was.rcNormalPosition;
    if (q.right > q.left) cfg.keep("board.at", fmt(L"%d,%d,%d,%d", q.left, q.top, q.right - q.left, q.bottom - q.top));
    board = nullptr, KillTimer(host, 344), tip_hide(); // first of all: destroying the window comes back here
    if (b->bar) SetWindowLongPtrW(b->bar->h, GWLP_HWNDPARENT, 0), b->bar->hide(false);
    DestroyWindow(b->h);
    delete b;
}
static LRESULT CALLBACK board_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Board* q = board;
    if (!q || (q->h && q->h != h)) return DefWindowProcW(h, m, w, l);
    const bool shift = GetKeyState(VK_SHIFT) < 0;
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT p;
        HDC d = BeginPaint(h, &p);
        if (q->dc) BitBlt(d, p.rcPaint.left, p.rcPaint.top, p.rcPaint.right - p.rcPaint.left, p.rcPaint.bottom - p.rcPaint.top, q->dc, p.rcPaint.left, p.rcPaint.top, SRCCOPY);
        EndPaint(h, &p);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(LoadCursorW(nullptr, q->tool == TEXT_ ? IDC_IBEAM : IDC_CROSS)); return TRUE; } break;
    case WM_SIZE: if (w != SIZE_MINIMIZED && q->h) q->layout(); return 0;
    case WM_MOVE: if (q->h) q->place_bar(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = {640, 420}; return 0;
    case WM_POINTERDOWN: case WM_POINTERUPDATE: case WM_POINTERUP: { // a pen or a finger; the mouse comes as always
        UINT32 n = GET_POINTERID_WPARAM(w);
        POINTER_INPUT_TYPE t = PT_POINTER;
        GetPointerType(n, &t);
        if (t != PT_PEN && t != PT_TOUCH) break;
        if (m == WM_POINTERDOWN) { if (q->finger) return 0; q->finger = n, SetFocus(h); } // one at a time: the hand that lies on the glass does not draw
        if (q->finger != n) return 0;
        POINTER_PEN_INFO v[32];
        UINT32 c = 0;
        if (t == PT_PEN) { c = 32; if (!GetPointerPenInfoHistory(n, &c, v)) c = 0; c = std::min(c, 32u); }
        else if (GetPointerInfo(n, &v[0].pointerInfo)) c = 1, v[0].pressure = 0, v[0].penFlags = 0;
        POINT o{};
        ClientToScreen(h, &o);
        for (UINT32 i = c; i-- > 0;) { // the newest is the first
            float x = (float)(v[i].pointerInfo.ptPixelLocation.x - o.x), y = (float)(v[i].pointerInfo.ptPixelLocation.y - o.y), p = v[i].pressure ? .35f + 1.1f * v[i].pressure / 1024 : 1;
            if (m == WM_POINTERDOWN) { q->down(x, y, p, (v[i].penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0, shift); break; }
            if (m == WM_POINTERUPDATE) q->move(x, y, p, shift);
        }
        if (m == WM_POINTERUP) q->finger = 0, q->up();
        return 0;
    }
    case WM_POINTERCAPTURECHANGED: if (q->finger) q->finger = 0, q->up(); return 0;
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN: SetFocus(h), SetCapture(h), q->down((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l), 1, false, shift); return 0;
    case WM_MOUSEMOVE: if (!q->finger) q->move((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l), 1, shift); return 0;
    case WM_CAPTURECHANGED: q->up(); return 0;
    case WM_LBUTTONUP: q->up(), ReleaseCapture(); return 0;
    case WM_MOUSEWHEEL: q->size = std::clamp(q->size + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1), 0, 2), q->keep(), q->touch(); return 0;
    case WM_CHAR: if (q->typing && w != 27 && !(GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 && w < 32)) q->type(wstring(1, (wchar_t)w)); return 0;
    case WM_KEYDOWN: {
        bool ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
        static const int by_key[] = {PEN, MARKER, LINE, ARROW, BOX, TEXT_, ERASER};
        if (w == VK_ESCAPE) { if (q->typing) q->end_text(); else board_close(); }
        else if (w == VK_F11) q->screen(!q->full);
        else if (ctrl && w == 'V' && q->typing) {
            if (OpenClipboard(h)) {
                wstring t;
                if (HANDLE d = GetClipboardData(CF_UNICODETEXT)) if (auto* s = (const wchar_t*)GlobalLock(d)) t.assign(s, wcsnlen(s, 2000)), GlobalUnlock(d);
                CloseClipboard(), std::erase(t, L'\r'), q->type(t);
            }
        }
        else if (ctrl && w == 'Z') q->back(shift);
        else if (ctrl && w == 'Y') q->back(true);
        else if (ctrl && w == 'C') q->export_(false);
        else if (ctrl && w == 'S') q->export_(true);
        else if (w == VK_PRIOR) q->go(q->at - 1);
        else if (w == VK_NEXT) q->go(q->at + 1);
        else if (q->typing) {}
        else if (w == VK_DELETE) q->clear();
        else if (!ctrl && w >= '1' && w <= '7') q->set_tool(by_key[w - '1']);
        return 0;
    }
#ifdef BARQ_PROF
    case WM_APP + 77: { // for tests: a picture of it
        BITMAPFILEHEADER fh{0x4d42, (DWORD)(54 + (size_t)q->w * q->hh * 4), 0, 0, 54};
        BITMAPINFOHEADER ih{40, q->w, -q->hh, 1, 32};
        write_file(data_dir() + fmt(L"\\s%lld.bmp", (long long)h), string((char*)&fh, 14) + string((char*)&ih, 40) + string((char*)q->px, (size_t)q->w * q->hh * 4));
        return 1;
    }
#endif
    case WM_QUERYENDSESSION: q->save(); return TRUE;
    case WM_CLOSE: board_close(); return 0;
    case WM_DPICHANGED: { auto* r = (RECT*)l; if (!q->full) SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}
void board_open() { // it is there already: in front
    if (board) { if (IsIconic(board->h)) ShowWindow(board->h, SW_RESTORE); return activate(board->h); }
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = board_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqBoard", c.style = CS_DBLCLKS, c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
        RegisterClassW(&c), cls = true;
    }
    POINT p;
    GetCursorPos(&p);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    RECT a = mi.rcWork;
    int w = (a.right - a.left) * 4 / 5, h = (a.bottom - a.top) * 4 / 5, x = a.left + (a.right - a.left - w) / 2, y = a.top + (a.bottom - a.top - h) / 2, v[4];
    if (swscanf_s(cfg.s("board.at").c_str(), L"%d,%d,%d,%d", v, v + 1, v + 2, v + 3) == 4 && v[2] >= 300 && v[3] >= 200) { RECT r{v[0], v[1], v[0] + v[2], v[1] + v[3]}; if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) x = v[0], y = v[1], w = v[2], h = v[3]; }
    auto* b = board = new Board;
    b->pages = board_read(read_file(file_()), b->at);
    if (b->pages.empty()) b->pages.push_back({}), b->page().dark = !th.light;
    for (auto& q : b->pages) for (auto& s : q.s) if (s->kind == TEXT_) measure(*s);
    swscanf_s(cfg.s("board.look", L"2,0,1").c_str(), L"%d,%d,%d", &b->tool, &b->col, &b->size);
    b->tool = std::clamp(b->tool, 0, TOOLS - 1), b->col = std::clamp(b->col, 0, 5), b->size = std::clamp(b->size, 0, 2);
    HWND wnd = CreateWindowExW(0, L"BarqBoard", T(L"Whiteboard", L"لوح الرسم"), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!wnd) { board = nullptr; delete b; return; }
    b->h = wnd;
    BOOL dark = !th.light;
    DwmSetWindowAttribute(wnd, 20, &dark, sizeof dark); // its title bar like the rest
    SetPropW(wnd, L"MicrosoftTabletPenServiceProperty", (HANDLE)(ULONG_PTR)0x10001); // a pen that rests is no right click
    auto* q = b->bar = new BoardBar;
    q->create(false), SetWindowLongPtrW(q->h, GWLP_HWNDPARENT, (LONG_PTR)wnd); // always above it
    b->layout();
    if (cfg.b("board.full", false)) GetWindowPlacement(wnd, &b->was), b->full = false, b->screen(true);
    ShowWindow(wnd, SW_SHOW), activate(wnd), b->place_bar(), q->show(true);
}
void board_end() { board_close(); }

bool selftest_board() {
    Page a, b;
    auto add = [](Page& p, Stroke s) { p.s.push_back(std::make_shared<Stroke>(std::move(s))); };
    add(a, {PEN, 1, 4, {{10, 10, .5f}, {60.25f, 12, 1}, {60, 80, 1.2f}}}), add(a, {BOX, 0, 5.5f, {{100, 100, 1}, {200, 160, 1}}}), add(a, {TEXT_, 2, 38, {{300, 300, 1}}, L"مرحبا | hi\nline two"});
    b.dark = b.grid = true, add(b, {MARKER, 3, 20, {{-40, 5, 1}, {500, 5, 1}}});
    int at = 0;
    auto v = board_read(board_write({a, b}, 1), at);
    bool ok = v.size() == 2 && at == 1 && v[0].s.size() == 3 && v[1].s.size() == 1 && v[1].dark && v[1].grid && !v[0].dark && v[0].s[2]->t == a.s[2]->t && v[0].s[0]->d.size() == 3 && std::abs(v[0].s[0]->d[1].x - 60.25f) < .01f && std::abs(v[0].s[0]->d[0].p - .5f) < .02f && std::abs(v[1].s[0]->d[0].x + 40) < .01f;
    string h = HEAD;
    ok &= board_read("", at).empty() && board_read("nothing\npage 0\n", at).empty() && board_read(h + "2 0 4 1 1 50\n", at).empty();
    v = board_read(h + "at 99\npage 0\n2 0 4 40 40 50\n9 0 4 1 1 50\n2 77 4 1 1 50\n2 0 9999 1 1 50\n2 0 nan 1 1 50\n2 0 4\n2 0 4 999999 1 50\n1 0 4 1 1 50\n5 0 30 1 1 50 |\nrubbish\n2 0 4 40 40 50 7\n", at);
    ok &= v.size() == 1 && at == 0 && v[0].s.size() == 2 && v[0].s[1]->d.size() == 1;
    string many = h;
    for (int i = 0; i < 40; ++i) many += "page 1\n";
    ok &= board_read(many, at).size() == MOST_PAGES;
    auto &pen = *a.s[0], &box = *a.s[1];
    ok &= near_(pen, 61, 50, 6) && !near_(pen, 20, 60, 6) && near_(box, 150, 101, 6) && !near_(box, 150, 130, 6);
    vector<Dot> d;
    for (int i = 0; i <= 100; ++i) d.push_back({(float)i, 0, 1});
    for (int i = 1; i <= 100; ++i) d.push_back({100, (float)i, 1});
    thin(d, .35f);
    ok &= d.size() == 3 && d[1].x == 100 && d[1].y == 0;
    ok &= right_(L"12 مرحبا") && !right_(L"hi مرحبا") && ink_col(0, true).r > .8f && ink_col(0, false).r < .2f;
    auto px = pic_pixels(220, 180, [&](Pic& p) { back_(p, {0, 0, 220, 180}, false, false), draw(p, box, false); });
    return ok && (px[100 * 220 + 150] & 255) < 90 && (px[130 * 220 + 150] & 255) > 230;
}
#ifdef BARQ_PROF
void test_board(int n) { // 0 what there is, 1 open, 2 close, 3 text, 4 picture into the data folder, 5 dark and squares, 6 next page, 7 undo, 8 redo, 9 the whole screen, 10.. tool, 20.. colour, 30 a line of a pen that is pressed
    if (n == 1) return board_open();
    if (n == 2) return board_close();
    if (!board) { if (!n) write_file(data_dir() + L"\\board_now.txt", "closed\n"); return; }
    auto& b = *board;
    if (n == 0) { string o = "page " + std::to_string(b.at + 1) + " of " + std::to_string(b.pages.size()); for (auto& p : b.pages) { size_t d = 0; for (auto& s : p.s) d += s->d.size(); o += ", " + std::to_string(p.s.size()) + " strokes " + std::to_string(d) + " points"; } write_file(data_dir() + L"\\board_now.txt", o + "\n"); }
    if (n == 3) b.type(ar ? L"مرحبا من اللوح\nسطر ثاني" : L"Hello from the board\nsecond line");
    if (n == 4) { int w, h; auto v = b.picture(w, h); write_file(data_dir() + L"\\board.png", png_bytes(v, w, h)); }
    if (n == 5) b.page().dark = !b.page().dark, b.page().grid = !b.page().grid, b.redraw_all(), b.changed();
    if (n == 6) b.go(b.at + 1);
    if (n == 7) b.back(false);
    if (n == 8) b.back(true);
    if (n == 9) b.screen(!b.full);
    if (n >= 10 && n < 20) b.set_tool(n - 10);
    if (n >= 20 && n < 30) b.col = n - 20, b.touch();
    if (n == 30) { b.down(b.w * .1f, b.hh * .5f, .3f, false, false); for (int i = 1; i < 160; ++i) b.move(b.w * (.1f + i * .004f), b.hh * (.5f + .08f * sinf(i * .16f)), .3f + 1.1f * (.5f + .5f * sinf(i * .1f)), false); b.up(); }
}
#endif
