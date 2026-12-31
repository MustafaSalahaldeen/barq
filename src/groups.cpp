// Groups of windows as tabs. Two or more windows share one place, and a small strip of ours above the front one says who is there.
// The other programs are only asked what everybody may ask: where a window is, and to move it. Nothing of theirs is changed,
// and no window is ever hidden or minimised here: the others simply lie behind the front one, at the same place. So whatever
// happens to Barq, every window is still there.
// Everything that reaches a window of another program is asynchronous: one that hangs holds nobody up.
#include "core.h"
#include <dwmapi.h>
#include <map>
#include <set>

static constexpr UINT_PTR T_FOLLOW = 403, T_SETTLE = 404, T_PULL = 405;
static const unsigned group_paints[] = {0x4a9eff, 0x4cc38a, 0xffb340, 0xff6b6b, 0xc47bff, 0x34c7c7};
static bool on() { return cfg.b("groups.on", false); }
static RECT seen_frame(HWND h) { // what is seen of it, without the invisible rim
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
    return r;
}
static bool gone_away(HWND h) { DWORD c = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c); return c != 0; } // on another desktop
static bool near_to(const RECT& a, const RECT& b) { return std::abs(a.left - b.left) < 2 && std::abs(a.top - b.top) < 2 && std::abs(a.right - b.right) < 2 && std::abs(a.bottom - b.bottom) < 2; }
static void put_at(HWND h, const RECT& to, HWND behind = nullptr) {
    if (!IsWindow(h) || IsIconic(h) || IsHungAppWindow(h)) return;
    RECT w, f = seen_frame(h);
    GetWindowRect(h, &w);
    if (IsZoomed(h)) f = w;
    SetWindowPos(h, behind, to.left - (f.left - w.left), to.top - (f.top - w.top), to.right - to.left + (f.left - w.left) + (w.right - f.right), to.bottom - to.top + (f.top - w.top) + (w.bottom - f.bottom), (behind ? 0 : SWP_NOZORDER) | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
}

// ================================================================ what can be reckoned
struct StripAt { RECT r; bool above; };
static StripAt strip_at(const RECT& f, const RECT& work, float s, int n, bool wide, bool right) { // above the title bar if there is room, otherwise a small handle at the upper edge
    const int hh = (int)std::lround(34 * s), fw = f.right - f.left;
    if (f.top - hh >= work.top) {
        int w = std::clamp((int)((n * 190 + 46) * s), (int)(120 * s), std::max((int)(120 * s), fw - (int)(20 * s))), x = right ? f.right - (int)(10 * s) - w : f.left + (int)(10 * s);
        x = std::clamp(x, (int)work.left, std::max((int)work.left, (int)work.right - w));
        return {{x, f.top - hh, x + w, f.top}, true};
    }
    int w = wide ? std::clamp((int)((n * 170 + 46) * s), (int)(120 * s), std::max((int)(120 * s), (int)(fw * .56f))) : (int)(96 * s), h = wide ? hh : (int)(9 * s), x = f.left + (int)(fw * (right ? .72f : .28f)) - w / 2, y = std::max(f.top, work.top); // not in the middle: the island lives there
    x = std::clamp(x, (int)work.left, std::max((int)work.left, (int)work.right - w));
    return {{x, y, x + w, y + h}, false};
}
static RECT into(const RECT& r, const RECT& from, const RECT& to) { // the same place on another screen, inside it
    int w = std::min(r.right - r.left, to.right - to.left), h = std::min(r.bottom - r.top, to.bottom - to.top);
    int x = std::clamp(to.left + r.left - from.left, to.left, to.right - w), y = std::clamp(to.top + r.top - from.top, to.top, to.bottom - h);
    return {x, y, x + w, y + h};
}
static int next_of(int at, int n, int step, const std::function<bool(int)>& ok) { // the next one that can be shown, or the same
    for (int i = 1; i < n; ++i) if (int k = ((at + step * i) % n + n) % n; ok(k)) return k;
    return at;
}

// ================================================================ a group
namespace {
struct Strip;
struct Team {
    vector<HWND> v;
    std::map<HWND, int> tries;
    size_t front = 0;
    unsigned col = 0;
    wstring name;
    RECT at{};                              // where the group is
    HMONITOR mon = nullptr;
    bool big = false, late = false;         // big: the front one is maximised; late: the others have still to be moved
    int grown = 0;                          // how often it became larger for one that can not be so small
    ULONGLONG said = 0, moved = 0;          // when we moved the front one ourselves, when the others were moved
    Strip* strip = nullptr;
    HWND top() const { return v[std::min(front, v.size() - 1)]; }
};
}
static vector<Team*> teams;
static HWND pulled = nullptr;               // the window the user is moving now
static HWND front_was = nullptr;            // the last window in front
static SIZE pulled_size;
static void team_go(Team& t, size_t i);
static void team_end(Team* t, bool apart);
static bool team_out(Team& t, HWND h);
static Team* team_of(HWND h) { for (auto* t : teams) if (std::find(t->v.begin(), t->v.end(), h) != t->v.end()) return t; return nullptr; }
static RECT work_of(HMONITOR m) { MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi); return mi.rcWork; }
static wstring title_of(HWND h) {
    const Win* w = nullptr;
    for (auto& q : wins) if (q.h == h) w = &q;
    if (lock_hides(h)) return w ? app_name(*w) : L"";
    wchar_t t[256]{};
    GetWindowTextW(h, t, 256); // of another program: Windows answers this itself
    return t;
}
static ID2D1Bitmap* icon_for(HWND h) { for (auto& w : wins) if (w.h == h) return icon(w.path); return nullptr; }
static void say(const wchar_t* t, const wstring& sub) { note_say({L"", 0xE737, t, sub, {0, 0, 0, 0}, true}, 4200); }

static void teams_touch();
static void team_menu(Team* t, HWND h, POINT p);
namespace {
struct Strip : Surface { // the tabs
    Team* t;
    bool above = true, wide = false, out = false;
    HWND held_ = nullptr;
    POINT from{};
    bool pulls = false;
    float begins = 34;
    explicit Strip(Team* q) : t(q) { rtl = ar; }
    bool wanted() const {
        HWND f = t->top();
        return !play.on && IsWindowVisible(f) && !IsIconic(f) && !gone_away(f) && !full_screen(t->mon);
    }
    void order() { // right in front of its window, never over other programs
        if (!h || !shown) return;
        HWND f = t->top(), before = GetWindow(f, GW_HWNDPREV);
        if (before == h) return;
        auto top = [](HWND x) { return (GetWindowLongW(x, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; };
        if (!top(f) && top(h)) SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE), before = GetWindow(f, GW_HWNDPREV);
        if (before != h) SetWindowPos(h, top(f) ? HWND_TOPMOST : before && !top(before) ? before : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    void fit() {
        if (!wanted()) { if (shown) wide = false, Surface::hide(false); return; }
        HWND f = t->top();
        mon = MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST), s = dpi_of(mon);
        auto q = strip_at(seen_frame(f), work_of(mon), s, (int)t->v.size(), wide, rtl);
        above = q.above;
        if (q.r.left != px || q.r.top != py || q.r.right - q.r.left != pw || q.r.bottom - q.r.top != ph) place(q.r.left, q.r.top, q.r.right - q.r.left, q.r.bottom - q.r.top);
        if (!shown) quiet = true, show();
        order();
    }
    void left() override { if (wide && !held_) wide = false, fit(), touch(); }
    void open_() { if (!above && !wide) wide = true, fit(), touch(); }
    LRESULT message(UINT m, WPARAM, LPARAM, bool&) override { if (m == WM_MOUSEMOVE) open_(); if (m == WM_CAPTURECHANGED) held_ = nullptr, pulls = out = false; return 0; }
    void tab(const Ev& e, HWND w) {
        auto i = std::find(t->v.begin(), t->v.end(), w);
        if (i == t->v.end()) return;
        size_t at = i - t->v.begin();
        if (e.kind == RCLICK) return ui([t = t, w, p = e.screen] { team_menu(t, w, p); });
        if (e.kind == MCLICK) { PostMessageW(w, WM_CLOSE, 0, 0); return; }
        if (e.kind == DOWN) { held_ = w, from = e.screen, pulls = out = false; return; }
        if (e.kind == DRAG && held_) {
            if (!pulls && std::abs(e.screen.x - from.x) + std::abs(e.screen.y - from.y) > 7 * s) pulls = true;
            if (!pulls) return;
            out = e.screen.y < py - 30 * s || e.screen.y > py + ph + 30 * s || e.screen.x < px - 60 * s || e.screen.x > px + pw + 60 * s;
            if (out) return;
            float n = (float)t->v.size(), w_ = (W() - begins - 6) / n;
            size_t to = (size_t)std::clamp((e.x - begins) / w_, 0.f, n - 1);
            if (to != at) { // another place in the row
                HWND f = t->top();
                t->v.erase(i), t->v.insert(t->v.begin() + to, w), t->front = std::find(t->v.begin(), t->v.end(), f) - t->v.begin();
            }
        }
        if (e.kind == UP && held_) {
            bool o = out, p = pulls;
            held_ = nullptr, pulls = out = false;
            ui([t = t, w, o, p, c = e.screen] {
                if (std::find(teams.begin(), teams.end(), t) == teams.end()) return;
                auto i = std::find(t->v.begin(), t->v.end(), w);
                if (i == t->v.end()) return;
                if (!p) return team_go(*t, i - t->v.begin());
                if (!o) return;
                RECT r = t->at;
                HMONITOR m = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
                OffsetRect(&r, c.x - 90 - r.left, c.y - 14 - r.top), r = into(r, work_of(m), work_of(m));
                team_out(*t, w), put_at(w, r), activate(w);
            });
        }
    }
    void paint() override {
        Col c = rgb(t->col);
        if (!above && !wide) { // only a small handle
            fill({0, 0, W(), H()}, 4, fade(rgb(0x101018), .55f)), fill({2, 1, W() - 4, H() - 3}, 3, c);
            hit(id("hnd"), {0, 0, W(), H()}, [this](const Ev&) { open_(); });
            return;
        }
        glass({0, 0, W(), H() + (above ? 12.f : 0)}, 11 * th.radius, .8f);
        fill({12, H() / 2 - 6, 12, 12}, 6, c);
        hit(id("dot"), {2, 0, 32, H()}, [this](const Ev& e) { ui([t = t, p = e.screen] { team_menu(t, nullptr, p); }); }, CLICK | RCLICK, t->name.empty() ? T(L"Group", L"المجموعة") : t->name);
        float x0 = 34;
        if (!t->name.empty() && W() > 90 * t->v.size() + 150) { // its name, if there is room
            float w = std::min(110.f, tw(t->name, 12, 700) + 6);
            text(t->name, {30, 0, w, H() - 1}, 12, c, LEFT, 700), x0 += w + 4;
        }
        const float n = (float)t->v.size(), w = (W() - x0 - 6) / n;
        begins = x0;
        for (size_t i = 0; i < t->v.size(); ++i) {
            HWND h_ = t->v[i];
            uint64_t q = id("tab", (uint64_t)(uintptr_t)h_);
            bool me = i == t->front, small_ = IsIconic(h_);
            Rc r{x0 + i * w, 4, w - 4, H() - 8};
            float a = held_ == h_ && out ? .35f : small_ ? .55f : 1;
            fill(r, 8 * th.radius, me ? fade(th.fill2, a) : fade(th.fill, hov(q) * a));
            if (me) fill({r.x + 8, r.b() - 2.5f, r.w - 16, 2.5f}, 1, c);
            if (auto* b = icon_for(h_)) img(b, {r.x + 7, r.cy() - 8, 16, 16}, 0, a);
            bool x = r.w > 96 && (me || hov(q) > .3f || hov(id("tx", (uint64_t)(uintptr_t)h_)) > .1f);
            if (r.w > 52) text(title_of(h_), {r.x + 29, r.y, r.w - 34 - (x ? 20 : 0), r.h - 1}, 12, fade(me ? th.text : th.dim, a), LEFT, me ? 600 : 400);
            hit(q, r, [this, h_](const Ev& e) { tab(e, h_); }, DOWN | DRAG | UP | RCLICK | MCLICK);
            if (x) iconbtn(id("tx", (uint64_t)(uintptr_t)h_), {r.r() - 24, r.cy() - 10, 20, 20}, 0xE711, [h_] { PostMessageW(h_, WM_CLOSE, 0, 0); }, T(L"Close this window", L"سكّر هالنافذة"), 8);
        }
    }
};
}

// ================================================================ together
static void again(UINT_PTR t, UINT ms);
static void team_follow(Team& t) { // the others go where the front one is
    ULONGLONG now = GetTickCount64();
    t.moved = now, t.late = false;
    HWND f = t.top();
    for (HWND h : t.v) {
        if (h == f || IsIconic(h) || IsHungAppWindow(h)) continue;
        t.tries[h] = 0;
        if (IsZoomed(h)) { if (t.big) continue; ShowWindowAsync(h, SW_SHOWNOACTIVATE); put_at(h, t.at, f); }
        else put_at(h, t.at);
    }
    again(T_SETTLE, 260);
}
static void team_seen(Team& t) { // the front one has moved, changed its size, was maximised or is back
    HWND h = t.top();
    if (IsIconic(h) || !IsWindowVisible(h)) { if (t.strip) t.strip->fit(); return; }
    const bool z = IsZoomed(h);
    ULONGLONG now = GetTickCount64();
    RECT f = seen_frame(h);
    HMONITOR m = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    bool changed = false;
    if (z) {
        if (HMONITOR was = MonitorFromRect(&t.at, MONITOR_DEFAULTTONEAREST); was != m) t.at = into(t.at, work_of(was), work_of(m)), changed = true;
        changed |= !t.big, t.big = true;
    } else {
        if (t.big && now - t.said < 700 && pulled != h) return; // it is just on its way to maximised
        bool was = t.big;
        t.big = false;
        if (!near_to(f, t.at)) {
            if (now - t.said < 700 && pulled != h) again(T_SETTLE, 260); // it is on its way to where we sent it
            else {
                bool grows = f.right - f.left != t.at.right - t.at.left || f.bottom - f.top != t.at.bottom - t.at.top;
                t.at = f, t.grown = 0;
                if (now - t.moved >= (grows ? 90u : 16u)) changed = true; else t.late = true, again(T_FOLLOW, grows ? 90 : 16);
            }
        }
        changed |= was;
    }
    t.mon = m;
    if (changed) team_follow(t);
    if (t.strip) t.strip->fit();
}
static void team_go(Team& t, size_t i) { // this one to the front
    if (i >= t.v.size()) return;
    HWND h = t.v[i];
    if (IsHungAppWindow(h)) return say(T(L"This window does not answer", L"هالنافذة ما بترد"), T(L"The others can still be used", L"الباقي شغالين عادي"));
    t.front = i, t.said = GetTickCount64(), t.grown = 0, t.tries.clear();
    if (t.big) { if (!IsZoomed(h)) ShowWindowAsync(h, SW_MAXIMIZE); }
    else if (IsZoomed(h)) ShowWindowAsync(h, SW_SHOWNOACTIVATE), put_at(h, t.at);
    else put_at(h, t.at);
    activate(h);
    SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    if (t.strip) t.strip->fit(), t.strip->touch();
    again(T_SETTLE, 260), teams_touch();
}
static void settle() { // did everybody arrive? Three times is enough: some windows can not be so small
    bool more = false;
    for (auto* t : teams) {
        HWND f = t->top();
        if (t->big || pulled == f) { if (pulled == f) more = true; continue; }
        for (HWND h : t->v) {
            if (IsIconic(h) || IsHungAppWindow(h) || (IsZoomed(h) && h != f)) continue;
            RECT r = seen_frame(h);
            if (near_to(r, t->at)) continue;
            if (++t->tries[h] <= 3) put_at(h, t->at), more = true;
            else if (h == f) t->at = r, t->said = 0, team_follow(*t); // then the others are as large as this one
            else if (int w = r.right - r.left, hh = r.bottom - r.top; (w > t->at.right - t->at.left + 2 || hh > t->at.bottom - t->at.top + 2) && t->grown < 2) { // nobody looks out behind the others
                ++t->grown, t->at.right = std::max(t->at.right, t->at.left + w), t->at.bottom = std::max(t->at.bottom, t->at.top + hh), t->said = GetTickCount64();
                put_at(f, t->at), team_follow(*t), t->tries.clear(), more = true;
                break;
            }
        }
        if (t->strip) t->strip->fit();
    }
    if (more) again(T_SETTLE, 260);
}
static void again(UINT_PTR what, UINT ms) {
    SetTimer(host, what, ms, [](HWND h, UINT, UINT_PTR id_, DWORD) {
        KillTimer(h, id_);
        if (id_ == T_FOLLOW) { for (auto* t : teams) if (t->late) team_follow(*t); }
        else settle();
    });
}

// ================================================================ what Windows tells
static std::map<DWORD, vector<HWINEVENTHOOK>> ears; // by thread, only for windows in a group
static HWINEVENTHOOK ear_front = nullptr, ear_move = nullptr;
static void ears_sync();
static const wchar_t* why_not(HWND h);
static bool always_front(HWND h) { return (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; }
static bool gone_or_hidden(HWND h) { return !IsWindow(h) || !IsWindowVisible(h); }
static void sweep() { // who is not there any more
    for (size_t k = teams.size(); k-- > 0;) {
        Team& t = *teams[k];
        for (size_t i = t.v.size(); i-- > 0;) {
            HWND h = t.v[i];
            if (!gone_or_hidden(h)) {
                if (i == t.front || !always_front(h) || always_front(t.top())) continue;
                say(T(L"This one can not be in a group", L"هاي ما بتزبط بمجموعة"), title_of(h) + L". " + why_not(h));
                if (!team_out(t, h)) break; // it would lie over all the others
                continue;
            }
            bool front = h == t.top(), used = front_was == h;
            int to = next_of((int)i, (int)t.v.size(), 1, [&](int n) { return !gone_or_hidden(t.v[n]) && !IsIconic(t.v[n]); });
            HWND next = front && to != (int)i ? t.v[to] : nullptr;
            if (!team_out(t, h)) { if (next && used) activate(next); break; } // only one was left
            if (next) { size_t n = std::find(t.v.begin(), t.v.end(), next) - t.v.begin(); if (used) team_go(t, n); else t.front = n, team_seen(t); }
        }
    }
}
static void CALLBACK heard(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG child, DWORD, DWORD) {
    if (obj != OBJID_WINDOW || child) return;
    Team* t = team_of(h);
    if (!t) return;
    const bool front = h == t->top();
    if (ev == EVENT_OBJECT_LOCATIONCHANGE) { if (front) team_seen(*t); }
    else if (ev == EVENT_OBJECT_NAMECHANGE) { if (t->strip) t->strip->touch(); }
    else if (ev == EVENT_OBJECT_DESTROY || ev == EVENT_OBJECT_HIDE) ui([] { sweep(); });
    else if (ev == EVENT_SYSTEM_MINIMIZESTART) {
        if (front) if (int n = next_of((int)t->front, (int)t->v.size(), 1, [&](int i) { return !IsIconic(t->v[i]) && !gone_or_hidden(t->v[i]); }); n != (int)t->front) return team_go(*t, n);
        if (t->strip) t->strip->fit(), t->strip->touch();
    } else if (ev == EVENT_SYSTEM_MINIMIZEEND) { t->tries.clear(); if (front) team_seen(*t); again(T_SETTLE, 260); if (t->strip) t->strip->touch(); }
    else if (ev == EVENT_OBJECT_CLOAKED || ev == EVENT_OBJECT_UNCLOAKED) { if (t->strip) t->strip->fit(); }
}
static void in_front(HWND f) {
    HWND h = GetAncestor(f, GA_ROOTOWNER);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return;
    front_was = h;
    if (Team* t = team_of(h)) {
        size_t i = std::find(t->v.begin(), t->v.end(), h) - t->v.begin();
        if (i != t->front) { // from the dock, with Alt+Tab, or by itself
            t->front = i, t->said = GetTickCount64(), t->tries.clear();
            if (t->big && !IsZoomed(h)) ShowWindowAsync(h, SW_MAXIMIZE);
            else if (!t->big && IsZoomed(h)) t->said = 0; // it was maximised on its own: then the group is
            else if (!t->big) put_at(h, t->at);
            again(T_SETTLE, 260);
        }
        team_seen(*t);
        if (t->strip) t->strip->touch();
    }
    for (auto* t : teams) if (t->strip) t->strip->order();
}

// ---------------------------------------------------------------- dropped onto another one, with a key held
static UINT held_key() { bool alt = cfg.s("groups.key", L"ctrl") == L"alt" || (cfg.s("zones.key", L"shift") == L"ctrl" && cfg.b("zones.on", true)); return alt ? VK_MENU : VK_CONTROL; }
#ifdef BARQ_PROF
static bool test_key = false;
static POINT test_at;
#endif
static bool key_held() {
#ifdef BARQ_PROF
    if (test_key) return true;
#endif
    return GetAsyncKeyState(held_key()) < 0;
}
static POINT mouse_at() {
#ifdef BARQ_PROF
    if (test_key) return test_at;
#endif
    POINT p{};
    GetCursorPos(&p);
    return p;
}
namespace {
struct Mark : Surface { // around the window that would take it
    HWND of = nullptr;
    void paint() override {
        fill({3, 3, W() - 6, H() - 6}, 12, fade(th.accent, .14f)), stroke({3, 3, W() - 6, H() - 6}, 12, th.accent, 3);
        wstring t = T(L"Together as tabs", L"مع بعض كتبويبات");
        float w = tw(t, 15, 700) + 40;
        fill({W() / 2 - w / 2, 22, w, 40}, 20, th.accent), text(t, {W() / 2 - w / 2, 22, w, 39}, 15, th.on_accent, CENTER, 700);
    }
};
}
static Mark* mark = nullptr;
static void mark_away() { if (mark) mark->hide(), mark->dead = true, mark = nullptr; }
static HWND below_mouse(POINT p) {
    struct Q { POINT p; HWND of; } q{p, nullptr};
    EnumWindows([](HWND h, LPARAM l) -> BOOL { // from front to back
        auto& q = *(Q*)l;
        if (h == pulled || !IsWindowVisible(h) || IsIconic(h) || (mark && h == mark->h)) return TRUE;
        for (auto* t : teams) if (t->strip && t->strip->h == h && t->strip->shown) if (RECT r; GetWindowRect(h, &r) && PtInRect(&r, q.p)) { q.of = t->top(); return FALSE; }
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        RECT r = seen_frame(h);
        if (pid == GetCurrentProcessId() || !PtInRect(&r, q.p) || gone_away(h) || (GetWindowLongW(h, GWL_EXSTYLE) & (WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW))) return TRUE;
        if (std::any_of(wins.begin(), wins.end(), [&](auto& w) { return w.h == h; })) q.of = h;
        return FALSE;
    }, (LPARAM)&q);
    return q.of;
}
static void CALLBACK pull_step(HWND h, UINT, UINT_PTR t, DWORD) {
    RECT r;
    if (!pulled || !GetWindowRect(pulled, &r)) { KillTimer(h, t), mark_away(); return; }
    bool size = pulled_size.cx && (r.right - r.left != pulled_size.cx || r.bottom - r.top != pulled_size.cy) && !IsZoomed(pulled);
    HWND of = key_held() && !size && !team_of(pulled) ? below_mouse(mouse_at()) : nullptr;
    if (!of) return mark_away();
    if (!mark) mark = new Mark, mark->through = true, mark->create(true);
    if (mark->of == of && mark->shown) return;
    RECT f = seen_frame(of);
    mark->of = of, mark->mon = MonitorFromWindow(of, MONITOR_DEFAULTTONEAREST), mark->s = dpi_of(mark->mon), mark->place(f.left, f.top, f.right - f.left, f.bottom - f.top), mark->show(), mark->touch();
}
static bool team_join(HWND to, HWND h, bool front);
static void CALLBACK moved_event(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG, DWORD, DWORD) {
    if (ev == EVENT_SYSTEM_FOREGROUND) return in_front(h);
    if (obj != OBJID_WINDOW) return;
    if (ev == EVENT_SYSTEM_MOVESIZESTART) {
        RECT r{};
        GetWindowRect(h, &r);
        pulled = h, pulled_size = {r.right - r.left, r.bottom - r.top};
        if (!team_of(h)) SetTimer(host, T_PULL, 50, pull_step); // only while a window is being moved
        return;
    }
    KillTimer(host, T_PULL);
    HWND of = mark && pulled == h && key_held() ? mark->of : nullptr;
    mark_away(), pulled = nullptr;
    if (Team* t = team_of(h)) team_seen(*t);
    if (of) ui([of, h] { team_join(of, h, true); });
}
static void ears_sync() {
    std::set<DWORD> want;
    if (on()) for (auto* t : teams) for (HWND h : t->v) if (DWORD tid = GetWindowThreadProcessId(h, nullptr)) want.insert(tid);
    for (auto i = ears.begin(); i != ears.end();) if (!want.count(i->first)) { for (auto k : i->second) UnhookWinEvent(k); i = ears.erase(i); } else ++i;
    for (DWORD tid : want) if (!ears.count(tid)) {
        DWORD pid = 0;
        for (auto* t : teams) for (HWND h : t->v) if (DWORD p; GetWindowThreadProcessId(h, &p) == tid) pid = p;
        for (auto [a, b] : {std::pair<DWORD, DWORD>{EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND}, {EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE}, {EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_NAMECHANGE}, {EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED}})
            if (auto k = SetWinEventHook(a, b, nullptr, heard, pid, tid, WINEVENT_OUTOFCONTEXT)) ears[tid].push_back(k);
    }
    auto one = [](HWINEVENTHOOK& k, bool w, DWORD a, DWORD b) { if (w && !k) k = SetWinEventHook(a, b, nullptr, moved_event, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS); if (!w && k) UnhookWinEvent(k), k = nullptr; };
    one(ear_front, !teams.empty(), EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND), one(ear_move, on(), EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND);
}

// ================================================================ in and out
static const wchar_t* why_not(HWND h) { // nullptr: it can be in a group
    if (!IsWindow(h)) return T(L"This window is gone", L"هالنافذة راحت");
    if (IsHungAppWindow(h)) return T(L"This window does not answer", L"هالنافذة ما بترد");
    if (!(GetWindowLongW(h, GWL_STYLE) & WS_THICKFRAME)) return T(L"Its size can not be changed", L"حجمها ما بيتغيّر");
    if (always_front(h)) return T(L"It always stays in front of all windows", L"هاي دايماً فوق كل النوافذ");
    SetLastError(0); // asks for nothing, and still Windows says no if the program runs as administrator
    if (!SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS) && GetLastError() == ERROR_ACCESS_DENIED) return T(L"It runs as administrator, so Barq may not move it", L"شغالة كمسؤول، وويندوز ما بيسمح لبرق يحركها");
    return nullptr;
}
static bool may(HWND h) { if (auto* w = why_not(h)) return say(T(L"This one can not be in a group", L"هاي ما بتزبط بمجموعة"), title_of(h) + L". " + w), false; return true; }
static bool team_join(HWND to, HWND h, bool front) { // h comes to the window "to", or into its group
    if (to == h || team_of(h) || !may(h)) return false;
    Team* t = team_of(to);
    if (!t) {
        if (!may(to)) return false;
        t = new Team, t->v = {to}, t->big = IsZoomed(to), t->mon = MonitorFromWindow(to, MONITOR_DEFAULTTONEAREST);
        static size_t n = 0;
        t->col = group_paints[n++ % std::size(group_paints)];
        if (t->big || IsIconic(to)) { // where it would be otherwise
            WINDOWPLACEMENT p{sizeof p};
            GetWindowPlacement(to, &p), t->at = p.rcNormalPosition;
            MONITORINFO mi{sizeof mi};
            GetMonitorInfoW(t->mon, &mi), t->at = into(t->at, mi.rcWork, mi.rcWork);
        } else t->at = seen_frame(to);
        teams.push_back(t), t->strip = new Strip(t), t->strip->create(false, L"Barq tabs");
    }
    if (t->v.size() >= 12) return false;
    t->v.push_back(h), t->tries.clear(), ears_sync();
    if (IsIconic(h)) ShowWindowAsync(h, SW_SHOWNOACTIVATE);
    if (front) team_go(*t, t->v.size() - 1);
    else { if (!t->big && IsZoomed(h)) ShowWindowAsync(h, SW_SHOWNOACTIVATE); put_at(h, t->at, t->top()), t->strip->fit(), t->strip->touch(), again(T_SETTLE, 260); }
    return teams_touch(), true;
}
static bool team_out(Team& t, HWND h) { // false: the group is no more
    auto i = std::find(t.v.begin(), t.v.end(), h);
    if (i == t.v.end()) return true;
    size_t at = i - t.v.begin();
    t.v.erase(i), t.tries.erase(h);
    if (at < t.front || t.front >= t.v.size()) t.front = t.front ? t.front - 1 : 0;
    if (t.v.size() < 2) return team_end(&t, false), false;
    ears_sync(), teams_touch();
    if (t.strip) t.strip->fit(), t.strip->touch();
    return true;
}
static void team_end(Team* t, bool apart) { // apart: each a little further, so that all of them are seen
    std::erase(teams, t);
    if (t->strip) t->strip->hide(false), t->strip->dead = true, t->strip = nullptr;
    if (apart && !t->big) {
        int n = 0, d = (int)(30 * dpi_of(t->mon));
        RECT w = work_of(t->mon);
        for (HWND h : t->v) if (h != t->top()) { RECT r = t->at; ++n, OffsetRect(&r, d * n, d * n), put_at(h, into(r, w, w)); }
    }
    delete t, ears_sync(), teams_touch(), PostMessageW(host, WM_NULL, 0, 0);
}
static void team_menu(Team* t, HWND h, POINT p) {
    if (std::find(teams.begin(), teams.end(), t) == teams.end()) return;
    vector<std::pair<int, wstring>> v;
    if (h) v = {{1, T(L"Take this one out", L"طلّع هاي من المجموعة")}, {2, T(L"Close this window", L"سكّر هالنافذة")}, {0, L""}};
    v.push_back({3, T(L"Name and colour", L"الاسم واللون")}), v.push_back({4, T(L"End the group", L"فك المجموعة")});
    int r = popup(host, p, v);
    if (std::find(teams.begin(), teams.end(), t) == teams.end()) return; // it took a while
    if (r == 1 && team_of(h) == t) { RECT to = t->at; HMONITOR m = t->mon; bool big = t->big; int d = (int)(40 * dpi_of(m)); OffsetRect(&to, d, d), team_out(*t, h); if (!big) put_at(h, into(to, work_of(m), work_of(m))); activate(h); }
    if (r == 2) PostMessageW(h, WM_CLOSE, 0, 0);
    if (r == 3) groups_open();
    if (r == 4) team_end(t, true);
}

// ================================================================ the window with the list
namespace {
struct Groups : WinFrame {
    Edit name_;
    Team* sel = nullptr;
    vector<HWND> picked;
    wstring told;
    static Groups* win;
    Groups() : WinFrame(0xE737, T(L"Groups of windows", L"مجموعات النوافذ")) { name_.changed = [this] { if (Team* t = at()) t->name = trim(name_.t.substr(0, 30)), t->strip ? t->strip->touch() : void(); }; }
    Team* at() { return std::find(teams.begin(), teams.end(), sel) == teams.end() ? nullptr : sel; }
    void closed() override { dead = true; if (win == this) win = nullptr; }
    void make(Team* t) {
        size_t n = 0;
        told.clear();
        auto v = picked;
        picked.clear();
        HWND first = t ? t->top() : nullptr;
        for (HWND h : v) {
            if (auto* w = why_not(h)) { told += (told.empty() ? L"" : L"\n") + title_of(h).substr(0, 40) + L": " + w; continue; }
            if (!first) { first = h; continue; }
            n += team_join(first, h, false);
        }
        if (Team* q = first ? team_of(first) : nullptr) sel = q, name_.put(q->name), team_go(*q, q->front), activate(h);
        else if (told.empty()) told = T(L"Choose two windows at least", L"اختار نافذتين على الأقل");
        touch();
    }
    void paint() override {
        Rc r = frame_();
        clip(r.in(-4, 0));
        size_t from = hits.size();
        float y = r.y - to(id("scr"), scroll, 24), y0 = y;
        fill({r.x, y, r.w, 54}, 14 * th.radius, th.fill), text(T(L"Windows together, with tabs above them", L"نوافذ مع بعض، وفوقهم تبويبات"), {r.x + 16, y, r.w - 90, 53}, 14, th.text, LEFT, 600);
        toggle(id("on"), {r.r() - 58, y + 16, 42, 22}, on(), [](bool q) { cfg.set("groups.on", q); }), y += 64;
        if (!on()) {
            text(T(L"Off. When it is on: hold Ctrl while you move a window onto another one and let go, or choose them here. All of them stay open and none is ever hidden.", L"مطفية. لما تشغّلها: كبّس Ctrl وإنت بتحرّك نافذة فوق نافذة ثانية واتركها، أو اختارهم من هون. كلهم بيضلوا مفتوحين وما في ولا وحدة بتختفي."), {r.x + 4, y, r.w - 8, 70}, 13, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
            most = 0, unclip();
            return;
        }
        Team* t = at();
        for (size_t k = 0; k < teams.size(); ++k) {
            Team* q = teams[k];
            bool me = q == t;
            float hh = 48.f + (me ? 56 + q->v.size() * 34.f : 0);
            Rc c{r.x, y, r.w, hh};
            fill(c, 14 * th.radius, me ? th.fill2 : mix(th.fill, th.fill2, hov(id("tm", k)))), fill({c.x + 16, y + 17, 14, 14}, 7, rgb(q->col));
            text(q->name.empty() ? fmt(T(L"Group %d", L"مجموعة %d"), (int)k + 1) : q->name, {c.x + 42, y, c.w - 220, 47}, 14, th.text, LEFT, 700);
            hit(id("tm", k), {c.x, y, c.w - 130, 48}, [this, q, me](const Ev&) { sel = me ? nullptr : q, name_.put(q->name), focus = nullptr; });
            button(id("end", k), {c.r() - 122, y + 9, 110, 30}, 0, T(L"End it", L"فكها"), [q] { ui([q] { if (std::find(teams.begin(), teams.end(), q) != teams.end()) team_end(q, true); }); });
            if (me) {
                float yy = y + 52;
                field(id("nm"), {c.x + 14, yy, c.w - 210, 34}, name_, T(L"Its name", L"اسمها"));
                for (int i = 0; i < (int)std::size(group_paints); ++i) {
                    Rc d{c.r() - 184 + i * 28.f, yy + 7, 20, 20};
                    fill(d, 10, rgb(group_paints[i]));
                    if (q->col == group_paints[i]) stroke(d.in(-3), 13, th.text, 2);
                    hit(id("gc", i), d.in(-3), [q, i](const Ev&) { q->col = group_paints[i]; if (q->strip) q->strip->touch(); });
                }
                yy += 44;
                for (size_t i = 0; i < q->v.size(); ++i, yy += 34) {
                    HWND h_ = q->v[i];
                    if (auto* b = icon_for(h_)) img(b, {c.x + 18, yy + 7, 18, 18});
                    text(title_of(h_), {c.x + 46, yy, c.w - 110, 32}, 13, i == q->front ? th.text : th.dim, LEFT, i == q->front ? 600 : 400);
                    hit(id("tw", i), {c.x + 10, yy, c.w - 70, 32}, [q, i](const Ev&) { ui([q, i] { if (std::find(teams.begin(), teams.end(), q) != teams.end()) team_go(*q, i); }); });
                    iconbtn(id("to", i), {c.r() - 46, yy + 2, 28, 28}, 0xE711, [q, h_] { ui([q, h_] { if (std::find(teams.begin(), teams.end(), q) != teams.end()) { RECT a = q->at; HMONITOR m = q->mon; int d = (int)(40 * dpi_of(m)); team_out(*q, h_), OffsetRect(&a, d, d), put_at(h_, into(a, work_of(m), work_of(m))); } }); }, T(L"Take it out", L"طلّعها"), 9);
                }
            }
            y += hh + 8;
        }
        std::erase_if(picked, [](HWND h_) { return !IsWindow(h_) || team_of(h_); });
        text(T(L"Open windows", L"النوافذ المفتوحة"), {r.x + 4, y + 2, r.w - 200, 30}, 13.5f, th.accent, LEFT, 700);
        button(id("mk"), {r.r() - 190, y, 190, 32}, 0, t ? T(L"Add them to this group", L"ضيفهم على هالمجموعة") : T(L"Put them together", L"اجمعهم مع بعض"), [this, t] { ui([this, t] { if (win == this) make(at() == t ? t : nullptr); }); }, picked.size() >= (t ? 1u : 2u)), y += 42;
        if (!told.empty()) { float n = 1.f + (float)std::count(told.begin(), told.end(), L'\n'); text(told, {r.x + 4, y, r.w - 8, n * 34}, 12.5f, rgb(0xff8a6b), LEFT, 400, TF_WRAP | TF_TOP), y += n * 34 + 4; }
        int n = 0;
        for (auto& w : wins) {
            if (team_of(w.h)) continue;
            Rc c{r.x, y, r.w, 38};
            uint64_t k = id("ow", (uint64_t)(uintptr_t)w.h);
            bool me = std::find(picked.begin(), picked.end(), w.h) != picked.end();
            fill(c, 10 * th.radius, me ? fade(th.accent, .22f) : fade(th.fill, .5f + hov(k)));
            if (auto* b = icon(w.path)) img(b, {c.x + 12, y + 10, 18, 18});
            text(lock_hides(w.h) ? app_name(w) : w.title, {c.x + 40, y, c.w - 90, 37}, 13, th.text);
            glyph(me ? 0xE73D : 0xE739, {c.r() - 38, y, 24, 38}, 15, me ? th.accent : th.dim);
            hit(k, c, [this, h_ = w.h](const Ev&) { auto i = std::find(picked.begin(), picked.end(), h_); if (i == picked.end()) picked.push_back(h_); else picked.erase(i); told.clear(); });
            y += 42, ++n;
        }
        if (!n) text(T(L"No others are open", L"ما في نوافذ ثانية مفتوحة"), {r.x + 4, y, r.w, 30}, 13, th.dim), y += 34;
        most = std::max(0.f, y - y0 - r.h), scroll = std::min(scroll, most);
        unclip(), trim_hits(from, r.in(-4, 0)), bar_(r, scroll);
    }
};
Groups* Groups::win = nullptr;
}
static void teams_touch() { if (Groups::win) Groups::win->touch(); }
void groups_open() {
    auto*& w = Groups::win;
    wins_refresh();
    if (!w) w = new Groups, w->start(660, 700, T(L"Groups of windows", L"مجموعات النوافذ"));
    w->show(true), w->touch(), activate(w->h);
}

// ================================================================ the rest
static bool key_got[2]{true, true};
void groups_sync() {
    if (demo) return;
    for (int i = 0; i < 2; ++i) {
        UnregisterHotKey(host, 400 + i), key_got[i] = true;
        Combo c = combo_read(cfg.s(i ? "groups.prev" : "groups.next"));
        if (c.vk && on() && keys_ours()) key_got[i] = RegisterHotKey(host, 400 + i, c.mods | MOD_NOREPEAT, c.vk) != 0;
    }
    if (!on()) { mark_away(), pulled = nullptr; while (!teams.empty()) team_end(teams.back(), false); }
    ears_sync(), teams_touch();
}
void groups_tick(bool locked) {
    if (teams.empty() || locked) return;
    sweep();
    for (auto* t : teams) if (t->strip) t->strip->fit();
}
void groups_windows() { if (!teams.empty()) sweep(); teams_touch(); }
void groups_key(int n) { // the next one, or the one before
    Team* t = team_of(GetAncestor(GetForegroundWindow(), GA_ROOTOWNER));
#ifdef BARQ_PROF
    if (!t && !teams.empty()) t = teams[0];
#endif
    if (t) if (int i = next_of((int)t->front, (int)t->v.size(), n == 401 ? -1 : 1, [&](int k) { return !IsIconic(t->v[k]) && !IsHungAppWindow(t->v[k]); }); i != (int)t->front) team_go(*t, i);
}
void groups_end() { while (!teams.empty()) team_end(teams.back(), false); ears_sync(); if (ear_move) UnhookWinEvent(ear_move), ear_move = nullptr; }
void groups_rows(Surface& u, Rows& s) {
    s.head(T(L"Groups as tabs", L"مجموعات كتبويبات"));
    s.sw(T(L"Windows together in one place", L"نوافذ مع بعض بنفس المكان"), T(L"With tabs above them. All stay open, none is hidden.", L"وفوقهم تبويبات. كلهم مفتوحين، وما في ولا وحدة مخفية."), "groups.on", false);
    if (!on()) return;
    s.pick(T(L"Held while you drop one on another", L"الزر وإنت بترمي نافذة فوق الثانية"), cfg.s("zones.key", L"shift") == L"ctrl" && cfg.b("zones.on", true) ? T(L"Ctrl is used by the zones, so it is Alt", L"Ctrl مأخوذ للأماكن، فبيصير Alt") : L"", "groups.key", L"ctrl", {{L"ctrl", L"Ctrl"}, {L"alt", L"Alt"}}, 180);
    for (int i = 0; i < 2; ++i) {
        const char* k = i ? "groups.prev" : "groups.next";
        Combo c = combo_read(cfg.s(k));
        Rc r = s.row(i ? T(L"Keys for the tab before", L"أزرار التبويب اللي قبل") : T(L"Keys for the next tab", L"أزرار التبويب اللي بعد"), !key_got[i] ? T(L"Another program has them: choose others", L"برنامج ثاني ماخذهم، اختار غيرهم") : c.vk ? L"" : T(L"None", L"بدون"), 58, 250);
        if (c.vk) { float cw = combo_caps(u, 0, 0, c, 13, 1, false); combo_caps(u, r.r() - 176 - cw, r.cy(), c, 13), u.iconbtn(id("grx", i), {r.r() - 166, r.cy() - 16, 32, 32}, 0xE711, [k] { cfg.set(k, wstring()); }, T(L"No keys", L"بدون أزرار"), 10); }
        u.button(id("grk", i), {r.r() - 126, r.cy() - 18, 114, 36}, 0, c.vk ? T(L"Change", L"تغيير") : T(L"Choose", L"اختار"), [c, k] { act_ask(ASK_KEYS, T(L"Keys for the tabs", L"أزرار التبويبات"), c, {}, [k](const Combo& n, const App&) { cfg.set(k, combo_write(n)); }); });
    }
    u.button(id("gropen"), {s.x, s.y, 220, 38}, 0xE737, T(L"Choose windows", L"اختار النوافذ"), groups_open, true), s.y += 48;
    u.text(T(L"Windows of programs that run as administrator can not be moved by Barq. Groups are not kept when Barq is closed; the windows stay where they are.", L"نوافذ البرامج الشغالة كمسؤول ما بيقدر برق يحركها. ولما تسكّر برق المجموعات بتنفك، والنوافذ بتضل مكانها."), {s.x + 4, s.y, s.w - 8, 42}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 48;
}

bool selftest_groups() {
    bool ok = true;
    RECT works[] = {{0, 46, 1920, 1080}, {-1440, 120, 0, 1020}, {1920, 0, 5760, 2160}};
    for (auto& w : works) for (float s : {1.f, 1.25f, 1.5f, 2.f}) for (int n = 2; n <= 12; ++n) for (bool wide : {false, true}) for (bool right : {false, true}) {
        RECT fs[] = {{w.left + 200, w.top + 200, w.left + 900, w.top + 700}, {w.left, w.top, w.right, w.bottom}, {w.left - 300, w.top + 90, w.left + 200, w.top + 500}, {w.right - 90, w.top + 120, w.right + 400, w.top + 600}, {w.left + 10, w.top + 12, w.left + 330, w.top + 300}};
        for (auto& f : fs) {
            auto q = strip_at(f, w, s, n, wide, right);
            ok &= q.r.left >= w.left && q.r.right <= w.right && q.r.top >= w.top && q.r.right > q.r.left && q.r.bottom > q.r.top;
            ok &= q.above ? q.r.bottom == f.top : q.r.top >= f.top && (wide || q.r.bottom - q.r.top < 20 * s); // nothing of the title bar is taken without being asked
        }
    }
    RECT a{100, 100, 900, 700}, big{-50, -50, 4000, 3000};
    for (auto& w : works) for (auto& r : {a, big}) { RECT q = into(r, works[0], w); ok &= q.left >= w.left && q.top >= w.top && q.right <= w.right && q.bottom <= w.bottom; }
    auto all = [](int) { return true; };
    ok &= next_of(0, 3, 1, all) == 1 && next_of(2, 3, 1, all) == 0 && next_of(0, 3, -1, all) == 2 && next_of(0, 3, 1, [](int i) { return i == 2; }) == 2 && next_of(1, 3, 1, [](int) { return false; }) == 1;
    return ok && near_to(a, a) && !near_to(a, big);
}
#ifdef BARQ_PROF
static HWND probe(int i) { for (auto& w : wins) if (w.title == fmt(L"P%d", i)) return w.h; return nullptr; }
void test_groups(int n, int l) {
    if (n != 406) wins_refresh();
    if (n == 402) { HWND f = nullptr; for (int i = 0; i < 9; ++i) if (l >> i & 1) if (HWND h = probe(i)) { if (f) team_join(f, h, false); else f = h; } }
    if (n == 403 && !teams.empty()) team_go(*teams[0], l);
    if (n == 404) { // P(low) is moved onto P(high) with the key held
        HWND a = probe(l & 15), b = probe(l >> 4 & 15);
        RECT r = seen_frame(b);
        test_at = {(r.left + r.right) / 2, r.top + 60}, test_key = true;
        moved_event(nullptr, EVENT_SYSTEM_MOVESIZESTART, a, OBJID_WINDOW, 0, 0, 0), pull_step(host, 0, T_PULL, 0);
        if (l & 256) return; // stays like this, for a picture
        moved_event(nullptr, EVENT_SYSTEM_MOVESIZEEND, a, OBJID_WINDOW, 0, 0, 0), test_key = false;
    }
    if (n == 405 && !teams.empty() && l < (int)teams[0]->v.size()) team_out(*teams[0], teams[0]->v[l]);
    if (n == 406) {
        wstring o;
        for (auto* t : teams) {
            o += fmt(L"group front %d big %d at %d,%d %dx%d strip %d above %d %d,%d %dx%d\n", (int)t->front, t->big, t->at.left, t->at.top, t->at.right - t->at.left, t->at.bottom - t->at.top, t->strip->shown, t->strip->above, t->strip->px, t->strip->py, t->strip->pw, t->strip->ph);
            for (HWND h : t->v) { RECT r = seen_frame(h); o += fmt(L"  %s %d,%d %dx%d min %d max %d seen %d\n", title_of(h).c_str(), r.left, r.top, r.right - r.left, r.bottom - r.top, IsIconic(h), IsZoomed(h), IsWindowVisible(h)); }
        }
        write_file(data_dir() + L"\\groups.txt", utf8(o.empty() ? L"no groups\n" : o));
    }
    if (n == 407) { groups_open(); if (l) { Groups::win->picked.clear(); for (int i = 0; i < 9; ++i) if (HWND h = probe(i); h && l >> i & 1) Groups::win->picked.push_back(h); if (l & 512 && !teams.empty()) Groups::win->sel = teams[0]; if (l & 1024) Groups::win->make(nullptr); } }
    if (n == 408 && !teams.empty()) PostMessageW(teams[0]->v[l], WM_CLOSE, 0, 0);
    if (n == 409 && !teams.empty()) team_end(teams[0], l != 0);
    if (n == 410 && !teams.empty()) teams[0]->strip->wide = l != 0, teams[0]->strip->fit(), teams[0]->strip->touch();
    if (n == 411) groups_key(l ? 401 : 400);
    if (n == 412) if (HWND h = probe(l)) in_front(h);
    if (n == 414 && !teams.empty()) { // pulls a tab with a made-up mouse: from, to, 16: out of the row
        auto* s = teams[0]->strip;
        float w = (s->W() - s->begins - 6) / teams[0]->v.size();
        HWND h = teams[0]->v[l & 3];
        auto e = [&](int kind, float x, int y) { Ev q; q.kind = kind, q.x = x, q.screen = {s->px + (int)(x * s->s), s->py + y}; return q; };
        float a = s->begins + w * ((l & 3) + .5f), b = s->begins + w * ((l >> 2 & 3) + .5f);
        s->tab(e(DOWN, a, 15), h), s->tab(e(DRAG, (a + b) / 2 + 9, l & 16 ? 200 : 15), h), s->tab(e(DRAG, b, l & 16 ? 300 : 15), h), s->tab(e(UP, b, l & 16 ? 300 : 15), h);
    }
    if (n == 413 && !teams.empty()) teams[0]->name = L"شغل", teams[0]->strip->touch();
}
#endif
