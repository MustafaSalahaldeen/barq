// Cards on the desktop, the calm screen, glass behind other programs, the monitor over games.
#include "core.h"
#include <powrprof.h>

const vector<Kind> card_kinds = {
    {L"clock", L"Clock", L"الساعة", 0xE823},      {L"date", L"Calendar", L"التقويم", 0xE787},  {L"weather", L"Weather", L"الطقس", 0xE706},
    {L"system", L"This PC", L"حالة الجهاز", 0xE9D9}, {L"todo", L"To do", L"المهام", 0xE73E}, {L"music", L"Music", L"الموسيقى", 0xE8D6},
};

// ================================================================ cards
// Settings: "kind:x:y:size" for each card, x and y in screen pixels.
struct Card : Surface {
    wstring kind;
    int index = 0;
    float zoom = 1;
    POINT grab{};
    bool moved = false;
    static SIZE base(const wstring& k) {
        if (k == L"clock") return {340, 170};
        if (k == L"date") return {190, 190};
        if (k == L"weather") return {340, 190};
        if (k == L"system") return {340, 170};
        if (k == L"todo") return {300, 236};
        return {340, 130};
    }
    LRESULT message(UINT m, WPARAM, LPARAM l, bool& done) override {
        if (m == WM_WINDOWPOSCHANGING) { // cards stay under every window
            auto* p = (WINDOWPOS*)l;
            if (!(p->flags & SWP_NOZORDER)) p->hwndInsertAfter = HWND_BOTTOM;
            done = true;
        }
        return 0;
    }
    void store() {
        auto v = cfg.list("cards", L"", L';');
        if (index < (int)v.size()) v[index] = fmt(L"%s:%d:%d:%.2f", kind.c_str(), px, py, zoom), cfg.v["cards"] = L"", cfg.setlist("cards", v, L';');
    }
    void paint() override {
        SIZE z = base(kind);
        Rc r{4, 4, (float)z.cx - 8, (float)z.cy - 8};
        float alpha_ = cfg.f("cards.glass", 1);
        if (alpha_ > .05f) glass(r, 26 * th.radius);
        hit(id("card"), {0, 0, W(), H()}, [this](const Ev& e) {
            if (e.kind == DOWN) { GetCursorPos(&grab), grab.x -= px, grab.y -= py, moved = false; }
            else if (e.kind == DRAG) {
                POINT p;
                GetCursorPos(&p);
                int nx = p.x - grab.x, ny = p.y - grab.y;
                if (!moved && std::abs(nx - px) + std::abs(ny - py) < 6) return;
                moved = true, mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
                place(nx / 10 * 10, ny / 10 * 10, pw, ph); // a grid of ten pixels
            } else if (e.kind == UP) { if (moved) store(); }
            else if (e.kind == RCLICK) {
                int c = popup(host, e.screen, {{1, T(L"Larger", L"أكبر")}, {2, T(L"Smaller", L"أصغر")}, {0, L""}, {3, T(L"Remove this card", L"إزالة الكرت")}, {4, T(L"Card settings", L"إعدادات الكروت")}});
                if (c == 1 || c == 2) zoom = std::clamp(zoom + (c == 1 ? .15f : -.15f), .7f, 2.2f), store();
                if (c == 3) { auto v = cfg.list("cards", L"", L';'); if (index < (int)v.size()) v.erase(v.begin() + index), cfg.setlist("cards", v, L';'); }
                if (c == 4) settings_open(L"cards");
            } else if (e.kind == CLICK && !moved) {
                if (kind == L"music") media_cmd(0);
                else if (kind == L"system") run(L"taskmgr.exe");
                else panel_open(L"home", {px, py, px + pw, py + ph}, mon);
            }
        }, CLICK | RCLICK | DOWN | DRAG | UP);
        if (kind == L"clock") {
            text(time_text(), {r.x, r.y + 18, r.w, 92}, 80, th.text, CENTER, 600);
            text(date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM"), {r.x, r.y + 112, r.w, 26}, 16, th.dim, CENTER, 500);
        } else if (kind == L"date") {
            text(date_text(L"MMMM"), {r.x, r.y + 18, r.w, 24}, 16, th.accent, CENTER, 700);
            text(date_text(L"d"), {r.x, r.y + 40, r.w, 88}, 76, th.text, CENTER, 600);
            text(date_text(L"dddd"), {r.x, r.y + 132, r.w, 24}, 15, th.dim, CENTER, 500);
        } else if (kind == L"weather") {
            if (!weather.ok) { text(T(L"Looking at the sky...", L"بشوف الجو..."), r, 14, th.dim, CENTER); return; }
            emoji(weather_emoji(weather.code, weather.day), {r.x + 18, r.y + 14, 60, 60}, 42);
            text(fmt(L"%.0f°", weather.t), {r.x + 90, r.y + 10, 110, 60}, 46, th.text, LEFT, 600);
            text(weather.city, {r.x + 170, r.y + 18, r.w - 190, 24}, 15, th.text, RIGHT, 600);
            text(weather_text(weather.code), {r.x + 170, r.y + 42, r.w - 190, 22}, 13, th.dim, RIGHT);
            int n = std::min(5, (int)weather.days.size() - 1);
            float cw = (r.w - 24) / std::max(1, n);
            for (int i = 0; i < n; ++i) {
                auto& d = weather.days[i + 1];
                float x = r.x + 12 + i * cw;
                text(d.name, {x, r.y + 88, cw, 18}, 12, th.dim, CENTER);
                emoji(weather_emoji(d.code, true), {x, r.y + 106, cw, 28}, 18);
                text(fmt(L"%.0f°", d.hi), {x, r.y + 134, cw, 18}, 13, th.text, CENTER, 600);
                text(fmt(L"%.0f°", d.lo), {x, r.y + 151, cw, 16}, 11.5f, th.dim, CENTER);
            }
        } else if (kind == L"system") {
            struct { const wchar_t* n; float v; wstring s; } q[3] = {{T(L"CPU", L"المعالج"), stats.cpu, fmt(L"%.0f%%", stats.cpu * 100)}, {T(L"Memory", L"الرام"), stats.ram, fmt(L"%.0f%%", stats.ram * 100)}, {L"C:", 0, L""}};
            for (auto& d : stats.disks) if (d.letter == L'C') q[2].v = (float)(1 - d.free_ / d.total), q[2].s = size_text(d.free_);
            for (int i = 0; i < 3; ++i) {
                float cx = r.x + r.w * (i + .5f) / 3;
                ring(cx, r.y + 66, 36, 8, q[i].v, q[i].v > .9f ? rgb(0xff6b6b) : th.accent, th.fill2);
                text(q[i].s, {cx - 50, r.y + 54, 100, 24}, i == 2 ? 12.f : 15.f, th.text, CENTER, 700);
                text(q[i].n, {cx - 50, r.y + 116, 100, 24}, 13, th.dim, CENTER, 500);
            }
        } else if (kind == L"todo") {
            text(T(L"To do", L"المهام"), {r.x + 20, r.y + 14, r.w - 40, 26}, 17, th.text, LEFT, 700);
            if (todos.empty()) text(T(L"All done. Click to add something.", L"كله خالص. اكبس لتضيف مهمة."), {r.x + 20, r.y + 46, r.w - 40, 40}, 13, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
            for (int i = 0; i < std::min(5, (int)todos.size()); ++i) {
                float y = r.y + 48 + i * 33.f;
                Rc b{r.x + 20, y + 5, 18, 18};
                fill(b, 6, todos[i].done ? th.accent : th.fill2);
                if (todos[i].done) glyph(0xE73E, b, 10, th.on_accent);
                text(todos[i].t, {r.x + 48, y, r.w - 66, 28}, 14, todos[i].done ? th.dim : th.text);
                hit(id("t", i), {r.x + 12, y, 34, 28}, [i](const Ev&) { if (i < (int)todos.size()) todos[i].done = !todos[i].done, todos_save(), panels_touch(), cards_tick(true); });
            }
        } else if (kind == L"music") {
            Rc a{r.x + 16, r.y + 16, 90, 90};
            if (media.art) img(media.art.Get(), a, 18 * th.radius);
            else fill(a, 18 * th.radius, th.fill2), glyph(0xE8D6, a, 30, th.dim);
            text(media.any ? media.title : T(L"Nothing is playing", L"ما في إشي شغّال"), {a.r() + 16, r.y + 28, r.w - 138, 26}, 16, th.text, LEFT, 650);
            text(media.artist, {a.r() + 16, r.y + 54, r.w - 138, 22}, 13.5f, th.dim);
            if (media.any) glyph(media.playing ? 0xE769 : 0xE768, {rtl ? r.x : a.r() + 12, r.y + 80, 26, 22}, 14, th.accent);
        }
    }
    float scale_() { return dpi_of(mon) * zoom; }
};
static vector<Card*> cards;
void cards_build() {
    if (demo) return;
    for (auto* c : cards) c->hide(), c->dead = true;
    cards.clear();
    if (!cfg.b("cards.on", true)) return;
    int n = 0;
    for (auto& e : cfg.list("cards", L"", L';')) {
        auto f = split(e, L':');
        int at = n++;
        if (f.size() < 3) continue;
        auto* c = new Card;
        c->kind = f[0], c->index = at, c->zoom = f.size() > 3 ? (float)_wtof(f[3].c_str()) : 1, c->rtl = ar && f[0] != L"system";
        POINT p{_wtoi(f[1].c_str()), _wtoi(f[2].c_str())};
        SIZE z = Card::base(f[0]);
        c->mon = MonitorFromPoint({p.x + z.cx / 2, p.y + z.cy / 2}, MONITOR_DEFAULTTONEAREST);
        c->s = c->scale_();
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(c->mon, &mi); // a screen that is gone must not take its cards along
        int w = (int)(z.cx * c->s), h = (int)(z.cy * c->s);
        p.x = std::clamp(p.x, mi.rcMonitor.left, std::max(mi.rcMonitor.left, mi.rcMonitor.right - w)), p.y = std::clamp(p.y, mi.rcMonitor.top, std::max(mi.rcMonitor.top, mi.rcMonitor.bottom - h));
        c->create(false);
        c->place(p.x, p.y, w, h);
        c->show();
        SetWindowPos(c->h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        cards.push_back(c);
    }
}
void cards_tick(bool minute) {
    static ULONGLONG stats_at;
    ULONGLONG now = GetTickCount64();
    bool st = now - stats_at > 3900;
    if (st) stats_at = now;
    for (auto* c : cards)
        if (minute || c->kind == L"music" || (st && c->kind == L"system")) c->touch();
}

// ================================================================ the calm screen
bool calm_on = false;
static ULONGLONG calm_since;
struct Calm : Surface {
    bool main = false;
    void paint() override {
        glass({-40, -40, W() + 80, H() + 80}, 0);
        fill({0, 0, W(), H()}, 0, rgb(0, .22f));
        if (!main) return;
        Col w = rgb(0xffffff, .97f), d = rgb(0xffffff, .72f);
        text(time_text(), {0, H() * .30f, W(), 170}, 150, w, CENTER, 600);
        text(date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM"), {0, H() * .30f + 168, W(), 40}, 26, d, CENTER, 500);
        float y = H() * .30f + 236;
        if (weather.ok) {
            wstring t = fmt(L"%.0f°  ", weather.t) + weather_text(weather.code) + L" · " + weather.city;
            float tw_ = tw(t, 18, 500);
            emoji(weather_emoji(weather.code, weather.day), {W() / 2 - tw_ / 2 - 40, y, 32, 32}, 22);
            text(t, {W() / 2 - tw_ / 2, y, tw_ + 4, 32}, 18, d, LEFT, 500);
        }
        if (media.any && media.playing) {
            float tw_ = std::min(400.f, std::max(tw(media.title, 17, 650), tw(media.artist, 14))), x = W() / 2 - (tw_ + 74) / 2;
            y += 70;
            img(media.art.Get(), {x, y, 58, 58}, 14);
            text(media.title, {x + 74, y + 6, tw_ + 4, 24}, 17, w, LEFT, 650), text(media.artist, {x + 74, y + 30, tw_ + 4, 22}, 14, d);
        }
    }
    LRESULT message(UINT m, WPARAM, LPARAM, bool&) override {
        static POINT was;
        POINT p;
        GetCursorPos(&p);
        if (m == WM_MOUSEMOVE && calm_on && GetTickCount64() - calm_since > 700 && std::abs(p.x - was.x) + std::abs(p.y - was.y) > 4) calm_end();
        if (m == WM_LBUTTONDOWN || m == WM_KEYDOWN || m == WM_RBUTTONDOWN) calm_end();
        if (m == WM_MOUSEMOVE) was = p;
        return 0;
    }
    void closed() override { dead = true; }
};
static vector<Calm*> calms;
static void calm_begin() {
    calm_on = true, calm_since = GetTickCount64();

    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT r, LPARAM) -> BOOL {
        auto* c = new Calm;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        c->mon = m, c->s = dpi_of(m), c->main = mi.dwFlags & MONITORINFOF_PRIMARY || !cfg.b("calm.main", true);
        c->create(true);
        c->place(r->left, r->top, r->right - r->left, r->bottom - r->top);
        c->show(true);
        c->offy = 0;
        calms.push_back(c);
        return TRUE;
    }, 0);
    shell_full_screen();
}
void calm_end() {
    if (!calm_on) return;
    calm_on = false;
    for (auto* c : calms) c->hide(true);
    calms.clear();
    shell_full_screen();
}
void calm_tick() {
    static wstring was;
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    DWORD idle = GetTickCount() - li.dwTime;
    if (calm_on) {
        if (idle < 900 && GetTickCount64() - calm_since > 1500) return calm_end();
        if (wstring n = time_text(); n != was) { was = n; for (auto* c : calms) c->touch(); }
        return;
    }
    bool now = cfg.v.count("calm.now");
    if (now) cfg.v.erase("calm.now");
    if (!now) {
        if (!cfg.b("calm.on", true) || idle < cfg.f("calm.min", 5) * 60000) return;
        ULONG st = 0; // a film, a call or a game keeps the screen on, and keeps us away as well
        CallNtPowerInformation(SystemExecutionState, nullptr, 0, &st, sizeof st);
        if (st & ES_DISPLAY_REQUIRED) return;
        QUERY_USER_NOTIFICATION_STATE q;
        if (SUCCEEDED(SHQueryUserNotificationState(&q)) && (q == QUNS_BUSY || q == QUNS_RUNNING_D3D_FULL_SCREEN || q == QUNS_PRESENTATION_MODE)) return;
    }
    calm_begin();
}

// ================================================================ glass behind other programs
// The window becomes a little see-through, and right below it lies a sheet with the blurred
// wallpaper. Nothing is loaded into the other program, and all of it is undone at the end.
struct Sheet { HWND win, sheet; HWINEVENTHOOK hook; HMONITOR mon; };
static vector<Sheet> sheets;
vector<HWND> glass_windows() {
    vector<HWND> v;
    for (auto& s : sheets) v.push_back(s.win);
    return v;
}
static LRESULT CALLBACK sheet_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT p;
        HDC dc = BeginPaint(h, &p);
        RECT r;
        GetWindowRect(h, &r);
        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        if (Wall* k = wall_of(mon)) {
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), k->w, -k->h, 1, 32, BI_RGB}};
            SetStretchBltMode(dc, HALFTONE), SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, mi.rcMonitor.left - r.left, mi.rcMonitor.top - r.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, 0, 0, k->w, k->h, k->px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        }
        EndPaint(h, &p);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static BYTE glass_alpha() { return (BYTE)(255 * (1 - .28f * cfg.f("glass.much", .5f))); }
static void sheet_fit(Sheet& s, bool moving) {
    if (moving || !IsWindowVisible(s.win) || IsIconic(s.win)) {
        ShowWindow(s.sheet, SW_HIDE);
        SetLayeredWindowAttributes(s.win, 0, moving ? 255 : glass_alpha(), LWA_ALPHA);
        return;
    }
    RECT r;
    DwmGetWindowAttribute(s.win, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r);
    SetLayeredWindowAttributes(s.win, 0, glass_alpha(), LWA_ALPHA);
    SetWindowPos(s.sheet, s.win, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(s.sheet, nullptr, FALSE);
}
static void CALLBACK sheet_event(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG child, DWORD, DWORD) {
    static HWND moving;
    if (obj != OBJID_WINDOW || child) return;
    for (auto& s : sheets) {
        if (s.win != h) continue;
        if (ev == EVENT_SYSTEM_MOVESIZESTART) moving = h, sheet_fit(s, true);
        else if (ev == EVENT_SYSTEM_MOVESIZEEND) moving = nullptr, sheet_fit(s, false);
        else if (ev == EVENT_OBJECT_LOCATIONCHANGE && moving != h) sheet_fit(s, false);
        return;
    }
}
static void sheet_drop(Sheet& s) {
    if (s.hook) UnhookWinEvent(s.hook);
    DestroyWindow(s.sheet);
    if (!IsWindow(s.win)) return;
    SetLayeredWindowAttributes(s.win, 0, 255, LWA_ALPHA);
    SetWindowLongW(s.win, GWL_EXSTYLE, GetWindowLongW(s.win, GWL_EXSTYLE) & ~WS_EX_LAYERED);
    RedrawWindow(s.win, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}
void glass_end() {
    for (auto& s : sheets) sheet_drop(s);
    bool had = !sheets.empty();
    sheets.clear();
    if (had) mark_restore();
}
void glass_refresh() { // called when windows come, go or change places
    if (demo) return;
    bool on = cfg.b("glass.on", false) && th.blur;
    if (!on) { if (!sheets.empty()) glass_end(); return; }
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = sheet_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqSheet";
        RegisterClassW(&c), cls = true;
    }
    auto apps = cfg.list("glass.apps", L"explorer.exe,notepad.exe");
    size_t before = sheets.size();
    std::erase_if(sheets, [&](Sheet& s) {
        bool keep = false;
        for (auto& w : wins) if (w.h == s.win) for (auto& a : apps) keep |= w.key.ends_with(a) || w.key.find(a.substr(0, a.find(L'.'))) != wstring::npos;
        if (!keep) sheet_drop(s);
        return !keep;
    });
    bool changed = sheets.size() != before;
    for (auto& w : wins) {
        if (sheets.size() >= 12 || std::any_of(sheets.begin(), sheets.end(), [&](auto& s) { return s.win == w.h; })) continue;
        bool want = false;
        for (auto& a : apps) want |= w.key.ends_with(a) || w.key.find(a.substr(0, a.find(L'.'))) != wstring::npos;
        if (!want || GetWindowLongW(w.h, GWL_EXSTYLE) & WS_EX_LAYERED || full_screen(w.mon)) continue;
        SetLastError(0);
        if (!SetWindowLongW(w.h, GWL_EXSTYLE, GetWindowLongW(w.h, GWL_EXSTYLE) | WS_EX_LAYERED) && GetLastError()) continue; // runs as administrator
        DWORD pid, tid = GetWindowThreadProcessId(w.h, &pid);
        Sheet s{w.h};
        s.sheet = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"BarqSheet", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        DWORD corner = 2; // round, as the window above it
        DwmSetWindowAttribute(s.sheet, 33, &corner, sizeof corner);
        s.hook = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_OBJECT_LOCATIONCHANGE, nullptr, sheet_event, pid, tid, WINEVENT_OUTOFCONTEXT);
        sheets.push_back(s), changed = true;
    }
    if (changed) mark_restore();
    for (auto& s : sheets) sheet_fit(s, false);
}
void glass_apply() { glass_end(), glass_refresh(); }

// ================================================================ the monitor over games
struct Overlay : Surface {
    vector<std::pair<wstring, wstring>> rows() {
        vector<std::pair<wstring, wstring>> v;
        for (auto& k : cfg.list("overlay.items", L"gpu,vram,cpu,ram,net,clock")) {
            if (k == L"cpu") v.push_back({L"CPU", fmt(L"%.0f%%", stats.cpu * 100)});
            if (k == L"gpu" && stats.gpu >= 0) v.push_back({L"GPU", fmt(L"%.0f%%  %.0f°", stats.gpu * 100, stats.gpu_temp)});
            if (k == L"vram" && stats.vram >= 0) v.push_back({L"VRAM", fmt(L"%.0f%%", stats.vram * 100)});
            if (k == L"ram") v.push_back({L"RAM", fmt(L"%.1f GB", stats.ram_used / 1073741824.)});
            if (k == L"net") v.push_back({L"NET", size_text(stats.down) + L"/s"});
            if (k == L"clock") v.push_back({L"", time_text()});
        }
        return v;
    }
    void layout() {
        POINT p{};
        GetCursorPos(&p);
        mon = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY), s = dpi_of(mon) * cfg.f("overlay.size", 1);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        int w = (int)(150 * s), h_ = (int)((rows().size() * 22 + 16) * s), at = (int)cfg.f("overlay.at", 1), m = 14, top = full_screen(mon) ? m : 56;
        place(at % 2 ? mi.rcMonitor.right - w - m : mi.rcMonitor.left + m, at < 2 ? mi.rcMonitor.top + top : mi.rcMonitor.bottom - h_ - top, w, h_);
    }
    void paint() override {
        fill({0, 0, W(), H()}, 12 * th.radius, rgb(0x08080c, cfg.f("overlay.back", .6f)));
        float y = 8;
        for (auto& [k, v] : rows()) {
            text(k, {12, y, 50, 22}, 12, th.accent, LEFT, 700);
            text(v, {50, y, W() - 62, 22}, 13, rgb(0xffffff), RIGHT, 600);
            y += 22;
        }
    }
};
static Overlay* over = nullptr;
void overlay_build() {
    if (demo) return;
    bool on = cfg.b("overlay.on", false);
    if (!on) { if (over) over->hide(), over->dead = true, over = nullptr; return; }
    if (!over) over = new Overlay, over->through = true, over->create(true);
    stats_tick(true), over->layout(), over->show();
}
void overlay_tick() {
    if (!over) return;
    over->layout();
    SetWindowPos(over->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

Surface* demo_card(const wchar_t* kind, int x, int y, float zoom) {
    auto* c = new Card;
    c->kind = kind, c->zoom = zoom, c->s = zoom, c->rtl = ar && wcscmp(kind, L"system");
    c->create(false);
    SIZE z = Card::base(kind);
    c->place(x, y, (int)(z.cx * zoom), (int)(z.cy * zoom));
    return c;
}
Surface* demo_calm() {
    auto* c = new Calm;
    c->main = true, c->create(true), c->place(0, 0, 1920, 1080);
    return c;
}
