// The workshop for moving wallpapers (barq:workshop): layers on one side, on the other a small picture of it that is alive.
// What it makes is one small file in the folder "walls", see made.cpp.
#include "filewin.h"
#include "made.h"
#include <commdlg.h>

static constexpr UINT_PTR T_SHOW = 400, T_KEEP = 401;
static void later_();
static void CALLBACK show_beat(HWND, UINT, UINT_PTR, DWORD);

// ================================================================ the small picture that is alive
struct WallShow {
    std::unique_ptr<Scene> sc;
    vector<uint32_t> back, px;
    int w = 0, h = 0, margin = 0;
    P2 look;
    ULONGLONG at = 0;
    void make(const Made& m, int w_, int h_) { // not while a window is being painted
        w = w_, h = h_, margin = cfg.b("live.depth", false) ? std::max(4, (int)(h / 1080.f * 26)) : 0;
        sc = made_scene(m, w + 2 * margin, h + 2 * margin);
        if (!sc) return;
        sc->live = true, sc->deep = margin > 0, still();
    }
    void still() { back = pic_pixels(w + 2 * margin, h + 2 * margin, [&](Pic& p) { sc->back(p); }), sc->stale = false; }
    void step(float dt, P2 to) { // to: where the mouse is, -1 to 1
        if (!sc) return;
        sc->step(dt, {});
        if (sc->stale) still();
        float f = std::min(1.f, dt * 4.5f);
        look.x += (to.x * margin - look.x) * f, look.y += (to.y * margin * .7f - look.y) * f;
        const int ox = std::clamp((int)std::lround(look.x), -margin, margin), oy = std::clamp((int)std::lround(look.y), -margin, margin), W = w + 2 * margin;
        px.resize((size_t)w * h);
        for (int y = 0; y < h; ++y) memcpy(px.data() + (size_t)y * w, back.data() + (size_t)(y + margin + oy) * W + margin + ox, w * 4);
        for (auto& b : sc->bits) {
            P2 n = sc->near_(b);
            POINT a{margin ? -(margin + ox) - (LONG)std::lround(ox * n.x) : 0, margin ? -(margin + oy) - (LONG)std::lround(oy * n.y) : 0};
            if (b.box.x + a.x < w && b.box.r() + a.x > 0 && b.box.y + a.y < h && b.box.b() + a.y > 0) sc->put(px.data(), {-a.x, -a.y, w - a.x, h - a.y}, b);
        }
    }
};

// ================================================================ the window
static const unsigned paints[] = {NO_COL, 0xffffff, 0xffd98a, 0xff9f5a, 0xe8505b, 0xc76bb0, 0x7c6cf0, 0x3a7bd5, 0x3fb0c4, 0x5aa352, 0x8a5a44, 0x1c2233};
struct Workshop : WinFrame {
    int n = 0, sel = 0, sure = 0;
    Made m;
    vector<std::pair<int, wstring>> all;
    vector<string> undo;
    string mark;                            // what was changed last: one long pull at a slider is one step back
    ULONGLONG mark_at = 0;
    bool adding = false, choosing = false, fresh = true, unsaved = false;
    Edit name_, says;
    wstring told;
    WallShow show_;
    Rc view;
    vector<std::pair<Made, ComPtr<ID2D1Bitmap>>> starts;
    ULONGLONG beat = 0;

    Workshop() : WinFrame(0xE790, T(L"Workshop for moving wallpapers", L"ورشة الخلفيات المتحركة")) {
        name_.changed = [this] { wstring t = clean(name_.t, 40); if (t != m.name) before("name"), m.name = t, change(); };
        says.changed = [this] { if (auto* l = at()) before("says"), l->t = clean(says.t, 60), change(); };
        list_();
        if (all.empty()) choosing = true; else load(all[0].first);
    }
    static wstring clean(wstring s, size_t most) { std::erase_if(s, [](wchar_t c) { return !file_plain(wstring(1, c), 1); }); return trim(s.substr(0, most)); }
    void list_() {
        all.clear();
        for (auto& [k, t] : made_list()) all.push_back({_wtoi(k.c_str() + 5), t});
    }
    WallLayer* at() { return n && sel >= 0 && sel < (int)m.v.size() ? &m.v[sel] : nullptr; }
    void pick(int i) { sel = std::clamp(i, 0, std::max(0, (int)m.v.size() - 1)), focus = nullptr; if (auto* l = at()) says.put(l->t); touch(); }
    void load(int k) {
        keep();
        Made q;
        if (!made_load(k, q)) { told = T(L"This one can not be read any more", L"هاي ما عادت تنقرأ"); list_(); return touch(); }
        n = k, m = q, undo.clear(), mark.clear(), sure = 0, told.clear(), choosing = adding = false, scroll = 0, name_.put(m.name), fresh = true, pick((int)m.v.size() - 1);
    }
    void make(Made q) {
        int k = 1;
        while (k < 99 && PathFileExistsW(made_path(k).c_str())) ++k; // a broken file keeps its place
        if (all.size() >= MOST_MADE || k >= 99) { told = T(L"These are all there can be", L"هاد أكثر عدد ممكن"); return touch(); }
        keep();
        n = k, m = q, undo.clear(), mark.clear(), sure = 0, told.clear(), choosing = adding = false, scroll = 0, name_.put(m.name), fresh = unsaved = true, keep(), pick((int)m.v.size() - 1);
    }
    void before(const string& what) { // one step back leads here
        ULONGLONG t = GetTickCount64();
        if (what != mark || t - mark_at > 900 || what.empty()) { undo.push_back(made_write(m)); if (undo.size() > 60) undo.erase(undo.begin()); }
        mark = what, mark_at = t;
    }
    void change() { fresh = unsaved = true, sure = 0, told.clear(), touch(), later_(); }
    void back() {
        int bad;
        Made q;
        if (undo.empty() || !made_read(undo.back(), q, bad)) return;
        undo.pop_back(), mark.clear(), m = q, name_.put(m.name), change(), pick(sel);
    }
    void keep() { // into its file; the screens that show it follow
        KillTimer(host, T_KEEP);
        if (!n || !unsaved) return;
        unsaved = false;
        SHCreateDirectoryExW(nullptr, (data_dir() + L"\\walls").c_str(), nullptr);
        if (!write_file(made_path(n), made_write(m))) { told = T(L"It can not be saved here", L"ما قدرت أحفظها هون"); return touch(); }
        list_(), settings_walls();
        if (used()) cfg.set("live.made", fmt(L"%lld", made_stamp(kind())));
    }
    wstring kind() const { return fmt(L"make:%d", n); }
    bool used() const { for (HMONITOR q : screens_all()) if (cfg.s(live_key(q).c_str()) == kind()) return true; return false; }
    void closed() override;

    // ------------------------------------------------------------ what can be done with the layers
    void add(int k) {
        if (m.v.size() >= MOST_LAYERS) { told = T(L"Fourteen layers are the most", L"أكثر إشي أربعطعش طبقة"); return touch(); }
        before("");
        WallLayer l = layer_new(k);
        if (layer_kinds[k].uses & U_SEED) l.seed = 1 + rand() % 999;
        if (k == L_WORDS) l.t = T(L"Good morning", L"صباح الخير");
        int to = std::clamp(sel + 1, 1, (int)m.v.size());
        m.v.insert(m.v.begin() + to, l), adding = false, change(), pick(to);
    }
    void copy() { if (auto* l = at(); l && sel && m.v.size() < MOST_LAYERS) { before(""); WallLayer q = *l; if (layer_kinds[q.kind].uses & U_SEED) q.seed = 1 + rand() % 999; m.v.insert(m.v.begin() + sel + 1, q), change(), pick(sel + 1); } }
    void drop() { if (at() && sel) before(""), m.v.erase(m.v.begin() + sel), change(), pick(sel - 1); }
    void move_(int i, int d) { // the sky stays behind everything
        if (i < 1 || i + d < 1 || i + d >= (int)m.v.size()) return;
        before(""), std::swap(m.v[i], m.v[i + d]), change(), pick(i + d);
    }
    void eye(int i) { if (i > 0 && i < (int)m.v.size()) before(""), m.v[i].off = !m.v[i].off, change(); }
    void surprise() {
        before("");
        wstring t = m.name;
        m = made_random((unsigned)rand() * 32768u + rand()), m.name = t, change(), pick((int)m.v.size() - 1);
    }
    void use(HMONITOR q) { // on this screen, or on all of them; once more: it is taken away again
        keep();
        bool on = true;
        for (HMONITOR s_ : screens_all()) if (!q || s_ == q) on &= cfg.s(live_key(s_).c_str()) == kind() && cfg.b("live.on", true);
        for (HMONITOR s_ : screens_all()) if (!q || s_ == q) cfg.set(live_key(s_).c_str(), on ? wstring() : kind());
        if (!on && !cfg.b("live.on", true)) cfg.set("live.on", true);
        settings_touch(), touch();
    }
    void take(const wstring& f) { // from somebody else: looked at strictly
        WIN32_FILE_ATTRIBUTE_DATA a;
        Made q;
        int bad = 1;
        if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &a) || a.nFileSizeHigh || a.nFileSizeLow > 16384 || !made_read(read_file(f), q, bad)) { told = fmt(T(L"This is no wallpaper that Barq understands (line %d). Nothing was taken from it", L"هاي مش خلفية برق بيفهمها (سطر %d). وما انأخذ منها إشي"), bad); return touch(); }
        make(q);
        if (n) told = T(L"It is here now", L"صارت عندك");
    }
    void import_() { COMDLG_FILTERSPEC f{L"Barq", L"*.barqwall"}; if (auto v = files_ask(h, true, &f); !v.empty()) take(v[0]); }
    void share() {
        keep();
        wchar_t f[MAX_PATH * 2]{};
        wstring nm = m.name.empty() ? L"Barq" : m.name;
        for (auto& c : nm) if (c < 32 || wcschr(L"\\/:*?\"<>|.", c)) c = L' ';
        wcsncpy_s(f, trim(nm).c_str(), _TRUNCATE);
        OPENFILENAMEW o{sizeof o, h};
        o.lpstrFilter = L"Barq (*.barqwall)\0*.barqwall\0", o.lpstrFile = f, o.nMaxFile = _countof(f), o.lpstrDefExt = L"barqwall", o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&o) && write_file(f, made_write(m))) told = T(L"Saved. It can be given to others", L"انحفظت، وبتقدر تعطيها لغيرك");
        touch();
    }
    void erase_() {
        if (sure != n) { sure = n; return touch(); }
        KillTimer(host, T_KEEP), unsaved = false;
        for (HMONITOR q : screens_all()) if (cfg.s(live_key(q).c_str()) == kind()) cfg.set(live_key(q).c_str(), wstring());
        DeleteFileW(made_path(n).c_str()), n = 0, m = {}, sure = 0, list_(), settings_walls();
        if (!all.empty()) load(all[0].first); else choosing = true;
        touch();
    }
    bool key(WPARAM k) override {
        if (k == 'Z' && GetKeyState(VK_CONTROL) < 0 && !focus) return back(), true;
        if (k == VK_DELETE && !focus) return drop(), true;
        if (k == VK_ESCAPE && focus) return focus = nullptr, true;
        if ((k == VK_UP || k == VK_DOWN) && !focus) return pick(sel + (k == VK_UP ? 1 : -1)), true;
        return WinFrame::key(k);
    }

    // ------------------------------------------------------------ how it looks
    void pull(const wchar_t* t, const char* tag, float& y, Rc r, float WallLayer::*f, float lo, float hi, const wchar_t* unit = L"%.0f") {
        auto* l = at();
        text(t, {r.x, y, 112, 28}, 13, th.dim), text(fmt(unit, l->*f), {r.r() - 50, y, 50, 28}, 13, th.dim, RIGHT, 600);
        slider(id(tag), {r.x + 116, y + 11, r.w - 116 - 58, 6}, (l->*f - lo) / (hi - lo), [=, this](float v) {
            auto* l = at();
            if (!l) return;
            float to = lo + v * (hi - lo);
            to = hi > 20 ? std::round(to) : std::round(to * 2) / 2;
            if (to != l->*f) before(string(tag) + std::to_string(sel)), l->*f = to, change();
        }), y += 31;
    }
    void colours(const wchar_t* t, const char* tag, float& y, Rc r, unsigned WallLayer::*f, bool own) {
        auto* l = at();
        text(t, {r.x, y, 112, 28}, 13, th.dim);
        auto set = [=, this](unsigned c) { if (auto* l = at(); l && l->*f != c) before(string(tag) + std::to_string(sel)), l->*f = c, change(); };
        float x = r.x + 104;
        bool known = false;
        for (int i = own ? 1 : 0; i < (int)std::size(paints); ++i, x += 19.4f) {
            Rc c{x, y + 6, 16, 16};
            if (paints[i] == NO_COL) fill(c, 9, th.fill2), line(c.x + 4, c.b() - 4, c.r() - 4, c.y + 4, th.dim, 1.4f); else fill(c, 9, rgb(paints[i]));
            bool me = l->*f == paints[i];
            known |= me;
            stroke(me ? c.in(-2.5f) : c, me ? 11.f : 9.f, me ? th.accent : th.line, me ? 2.f : 1.f);
            hit(id(tag, i + 100), c.in(-2), [=](const Ev&) { set(paints[i]); }, CLICK, paints[i] == NO_COL ? T(L"By itself", L"لحاله") : L"");
        }
        Rc c{x, y + 6, 16, 16};
        if (!known) fill(c, 9, rgb(l->*f & 0xffffff)), stroke(c.in(-2.5f), 11, th.accent, 2); else fill(c, 9, th.fill2), glyph(0xE710, c, 9, th.dim);
        hit(id(tag, 99), c.in(-2), [=, this](const Ev&) {
            static COLORREF mine[16]{};
            auto* l = at();
            if (!l) return;
            unsigned v = l->*f == NO_COL ? 0x808080 : l->*f;
            CHOOSECOLORW q{sizeof q, h, nullptr, RGB(v >> 16 & 255, v >> 8 & 255, v & 255), mine, CC_FULLOPEN | CC_RGBINIT};
            if (ChooseColorW(&q)) set((unsigned)GetRValue(q.rgbResult) << 16 | GetGValue(q.rgbResult) << 8 | GetBValue(q.rgbResult));
        }, CLICK, T(L"Another colour", L"لون ثاني")), y += 32;
    }
    float chip(uint64_t q, float x, float& y, Rc r, wchar_t g, const wstring& t, bool on, std::function<void()> f) { // returns where the next one begins
        float w = tw(t, 12.5f, 600) + (g ? 38 : 22);
        if (x + w > r.r()) x = r.x, y += 34;
        fill({x, y, w, 28}, 14, on ? th.accent : mix(th.fill, th.fill2, hov(q)));
        if (g) glyph(g, {x + 9, y, 16, 28}, 12, on ? th.on_accent : th.accent);
        text(t, {x + (g ? 29 : 11), y, w - (g ? 34 : 14), 27}, 12.5f, on ? th.on_accent : th.text, LEFT, 600);
        hit(q, {x, y, w, 28}, [f](const Ev&) { f(); });
        return x + w + 5;
    }
    void props(Rc r) {
        const float y0 = r.y - to(id("scr"), scroll, 24);
        float y = y0;
        text(T(L"Layers, the front one first", L"الطبقات، القدّامية أول"), {r.x, y, r.w - 130, 30}, 13.5f, th.accent, LEFT, 700);
        button(id("addl"), {r.r() - 116, y, 116, 30}, adding ? 0xE70E : 0xE710, T(L"Add", L"أضف"), [this] { adding = !adding, touch(); }, !adding), y += 38;
        if (adding) {
            float x = r.x;
            for (int k = 1; k < L_KINDS; ++k) x = chip(id("ak", k), x, y, r, layer_kinds[k].icon, T(layer_kinds[k].en, layer_kinds[k].arb), false, [this, k] { add(k); });
            y += 40;
        }
        for (int i = (int)m.v.size(); i-- > 0;) {
            auto& l = m.v[i];
            auto& k = layer_kinds[l.kind];
            Rc c{r.x, y, r.w, 31};
            uint64_t q = id("lay", i);
            bool me = i == sel;
            fill(c, 9 * th.radius, me ? fade(th.accent, .22f) : fade(th.fill, .5f + hov(q)));
            if (me) stroke(c, 9 * th.radius, th.accent, 1.4f);
            glyph(k.icon, {c.x + 8, c.y, 20, c.h}, 13, l.off ? th.dim : th.accent);
            text(wstring(T(k.en, k.arb)) + (l.kind == L_WORDS && !l.t.empty() ? L": " + l.t : L""), {c.x + 36, c.y, c.w - 140, c.h - 1}, 13, l.off ? th.dim : th.text, LEFT, 600);
            hit(q, c, [this, i](const Ev&) { pick(i); });
            if (i) {
                iconbtn(id("lu", i), {c.r() - 98, c.y + 2, 27, 27}, 0xE70E, [this, i] { move_(i, 1); }, T(L"Further to the front", L"لقدّام"), 10);
                iconbtn(id("ld", i), {c.r() - 70, c.y + 2, 27, 27}, 0xE70D, [this, i] { move_(i, -1); }, T(L"Further back", L"لورا"), 10);
                iconbtn(id("le", i), {c.r() - 34, c.y + 2, 27, 27}, l.off ? 0xED1A : 0xE7B3, [this, i] { eye(i); }, l.off ? T(L"Show it", L"بيّنها") : T(L"Hide it", L"خبّيها"), 13);
            }
            y += 34;
        }
        y += 8;
        if (auto* l = at()) {
            auto& k = layer_kinds[l->kind];
            text(T(k.en, k.arb), {r.x, y, r.w - 80, 28}, 13.5f, th.accent, LEFT, 700);
            if (sel) iconbtn(id("cpy"), {r.r() - 66, y - 1, 30, 30}, 0xE8C8, [this] { copy(); }, T(L"One more like it", L"كمان وحدة زيها"), 12), iconbtn(id("rem"), {r.r() - 32, y - 1, 30, 30}, 0xE74D, [this] { drop(); }, T(L"Remove", L"إزالة"), 12);
            y += 34;
            auto looks = split(T(k.looks_en, k.looks_ar), L',');
            if (looks.size() > 1 && looks.size() <= 4) segs(id("look"), {r.x, y, r.w, 32}, looks, l->look, [this](int i) { if (auto* l = at()) before(""), l->look = i, change(); }), y += 40;
            else if (looks.size() > 4) { float x = r.x; for (int i = 0; i < (int)looks.size(); ++i) x = chip(id("lk", i), x, y, r, 0, looks[i], i == l->look, [this, i] { if (auto* l = at()) before(""), l->look = i, change(); }); y += 38; }
            if (k.uses & U_TEXT) field(id("says"), {r.x, y, r.w, 36}, says, T(L"What it says", L"شو مكتوب")), y += 44;
            if (k.uses & U_X) pull(T(L"Sideways", L"يمين ويسار"), "px", y, r, &WallLayer::x, 0, 100);
            if (k.uses & U_Y) pull(l->kind == L_STARS || l->kind == L_SHOOT ? T(L"Down to", L"لحد وين") : T(L"Up and down", L"فوق وتحت"), "py", y, r, &WallLayer::y, 0, 100);
            if (k.uses & U_SIZE) pull(T(L"Size", L"الحجم"), "psize", y, r, &WallLayer::size, 25, k.big, L"%.0f%%");
            if (k.uses & U_MANY) pull(T(L"How much", L"قديش"), "pmany", y, r, &WallLayer::amount, 1, 10, L"%g");
            if (k.uses & U_SPEED) pull(T(L"Speed", L"السرعة"), "pspeed", y, r, &WallLayer::speed, 0, 10, L"%g");
            if (k.uses & U_DEPTH) pull(T(L"Closeness", L"القرب"), "pdepth", y, r, &WallLayer::depth, 0, 10, L"%g");
            if (l->kind != L_SKY || l->look == 1) {
                if (k.uses & U_COL) colours(l->kind == L_SKY ? T(L"At the top", L"من فوق") : T(L"Colour", L"اللون"), "c1", y, r, &WallLayer::col, l->kind == L_SKY);
                if (k.uses & U_COL2) colours(T(L"At the bottom", L"من تحت"), "c2", y, r, &WallLayer::col2, true);
            }
            if (k.uses & U_SEED && l->kind != L_WALK) button(id("shape"), {r.x, y + 2, 190, 32}, 0xE8B1, T(L"Another shape", L"شكل ثاني"), [this] { if (auto* l = at()) before(""), l->seed = 1 + rand() % 999, change(); }), y += 42;
        }
        most = std::max(0.f, y - y0 - r.h), scroll = std::min(scroll, most);
    }
    void starts_(Rc r) {
        text(T(L"What shall it begin with?", L"بشو بتحب نبدأ؟"), {r.x, r.y, r.w, 30}, 16, th.text, LEFT, 700);
        text(T(L"All of it can be changed afterwards", L"كل إشي بيتغيّر بعدين"), {r.x, r.y + 28, r.w, 22}, 12.5f, th.dim);
        const float w = (r.w - 28) / 3, h_ = w * 9 / 16;
        for (size_t i = 0; i < starts.size() && i < 6; ++i) {
            Rc c{r.x + (i % 3) * (w + 14), r.y + 64 + (i / 3) * (h_ + 42), w, h_};
            uint64_t q = id("st", i);
            fill(c, 12 * th.radius, th.fill2), img(starts[i].second.Get(), c.in(-hov(q)), 12 * th.radius), stroke(c, 12 * th.radius, hov(q) > .1f ? fade(th.accent, hov(q)) : th.line, 1.5f);
            text(starts[i].first.name, {c.x + 3, c.b() + 5, w - 6, 24}, 13.5f, th.text, LEFT, 600);
            hit(q, c, [this, i](const Ev&) { if (i < starts.size()) make(starts[i].first); });
        }
        float y = r.y + 64 + 2 * (h_ + 42) + 6;
        button(id("srp"), {r.x, y, 180, 38}, 0xE734, T(L"Surprise me", L"فاجئني"), [this] { make(made_random((unsigned)rand() * 32768u + rand())); }, true);
        if (n) button(id("nvm"), {r.x + 190, y, 130, 38}, 0, T(L"Never mind", L"خلص بلاش"), [this] { choosing = false, touch(); });
        text(told, {r.x, y + 46, r.w, 24}, 12.5f, th.dim);
    }
    void paint() override {
        Rc r = frame_();
        float x = r.x;
        for (auto& [k, t] : all) { // which one
            float w = std::min(150.f, tw(t, 13, 600) + 28);
            if (x + w > r.r() - 236) break;
            uint64_t q = id("tab", k);
            bool me = k == n && !choosing;
            fill({x, r.y, w, 32}, 16, me ? th.accent : mix(th.fill, th.fill2, hov(q))), text(t, {x + 12, r.y, w - 22, 31}, 13, me ? th.on_accent : th.text, CENTER, 600);
            hit(q, {x, r.y, w, 32}, [this, k_ = k](const Ev&) { load(k_); }), x += w + 6;
        }
        button(id("new"), {r.r() - 226, r.y, 104, 32}, 0xE710, T(L"New", L"جديدة"), [this] { choosing = true, touch(); }, !n);
        button(id("imp"), {r.r() - 114, r.y, 114, 32}, 0xE8E5, T(L"From a file", L"من ملف"), [this] { import_(); });
        Rc b{r.x, r.y + 44, r.w, r.h - 44};
        view = {};
        if (choosing || !n) return starts_(b);
        Rc v{b.x, b.y, 600, 338};
        fill(v, 14, rgb(0x10131f)), view = v;
        hit(id("view"), v, [this](const Ev& e) { // the chosen layer goes where the mouse pulls it
            auto* l = at();
            if (!l || !(layer_kinds[l->kind].uses & U_Y) || e.kind == UP) return;
            float x = std::clamp(std::round((ar ? 1 - e.fx : e.fx) * 100), 0.f, 100.f), y = std::clamp(std::round(e.fy * 100), 0.f, 100.f); // the picture is never mirrored
            before("pull" + std::to_string(sel));
            if (layer_kinds[l->kind].uses & U_X) l->x = x;
            l->y = y, change();
        }, DRAG | DOWN);
        float y = v.b() + 12;
        text(T(L"On the desktop", L"على سطح المكتب"), {v.x, y, 120, 34}, 13, th.dim);
        auto ms = screens_all();
        auto on = [&](HMONITOR q) { return cfg.b("live.on", true) && cfg.s(live_key(q).c_str()) == kind(); };
        bool every = true;
        float bx = v.x + 124;
        for (HMONITOR q : ms) every &= on(q);
        if (ms.size() > 1) for (size_t i = 0; i < ms.size() && i < 5; ++i) button(id("scr", i), {bx, y, 58, 34}, 0, std::to_wstring(i + 1), [this, q = ms[i]] { use(q); }, on(ms[i])), bx += 64;
        button(id("scra"), {bx, y, 150, 34}, every ? 0xE73E : 0, ms.size() > 1 ? T(L"All screens", L"كل الشاشات") : every ? T(L"It is there", L"محطوطة") : T(L"Put it there", L"حطها"), [this] { use(nullptr); }, every);
        y += 46;
        field(id("nam"), {v.x, y, 250, 36}, name_, T(L"Its name", L"اسمها"));
        button(id("srp"), {v.x + 260, y, 160, 36}, 0xE734, T(L"Surprise me", L"فاجئني"), [this] { surprise(); });
        button(id("und"), {v.x + 430, y, 170, 36}, 0xE7A7, T(L"One step back", L"خطوة لورا"), [this] { back(); }, !undo.empty());
        y += 46;
        button(id("shr"), {v.x, y, 122, 36}, 0xE72D, T(L"Share", L"شارك"), [this] { share(); });
        button(id("del"), {v.x + 130, y, 122, 36}, 0xE74D, sure == n ? T(L"Really?", L"أكيد؟") : T(L"Delete", L"احذف"), [this] { erase_(); });
        text(T(L"Depth with the mouse", L"عمق مع الماوس"), {v.x + 270, y, 190, 36}, 13, th.dim, RIGHT), toggle(id("dep"), {v.x + 472, y + 7, 40, 22}, cfg.b("live.depth", false), [this](bool q) { cfg.set("live.depth", q), fresh = true, touch(); });
        y += 44;
        text(!told.empty() ? told : wstring(T(L"Pull in the picture to move the chosen layer. A shared file holds these settings and nothing else: no pictures, no paths.", L"اسحب بالصورة لتحرّك الطبقة المختارة. الملف اللي بتشاركه فيه هالإعدادات بس: لا صور ولا مسارات.")), {v.x + 2, y, v.w - 4, 40}, 12, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
        Rc p{v.r() + 24, b.y, r.r() - v.r() - 38, b.h};
        size_t from = hits.size();
        clip(p.in(-4, 0)), props(p), unclip(), trim_hits(from, p.in(-4, 0)), bar_(p, scroll);
    }
    // The small picture goes right onto the finished one: painting the whole window for it would be a waste.
    RECT where_() const { float x = rtl ? W() - view.x - view.w : view.x; return {(LONG)std::lround(x * s), (LONG)std::lround(view.y * s), (LONG)std::lround((x + view.w) * s), (LONG)std::lround((view.y + view.h) * s)}; }
    void onto() {
        unsigned* to = raw();
        RECT q = where_();
        if (!to || !view.w || q.right - q.left != show_.w || q.bottom - q.top != show_.h || show_.px.empty() || q.left < 0 || q.top < 0 || q.right > pw || q.bottom > ph) return;
        const float rad = 14 * s;
        for (int y = 0; y < show_.h; ++y) {
            float d = std::max(0.f, rad - std::min(y + .5f, show_.h - y - .5f));
            int in_ = d > 0 ? (int)std::ceil(rad - std::sqrt(std::max(0.f, rad * rad - d * d))) : 0; // round corners
            const uint32_t* a = show_.px.data() + (size_t)y * show_.w;
            unsigned* o = to + (size_t)(q.top + y) * pw + q.left;
            for (int x = in_; x < show_.w - in_; ++x) o[x] = a[x] | 0xff000000;
        }
    }
    void painted() override { onto(); }
    void tick() {
        ULONGLONG t = GetTickCount64();
        if (choosing && starts.empty()) { // six small pictures, once
            for (auto& q : made_starts()) {
                auto sc = made_scene(q, 480, 270);
                for (int i = 0; i < 20; ++i) sc->step(.1f, {});
                auto px = pic_pixels(480, 270, [&](Pic& p) { sc->back(p); for (auto& b : sc->bits) sc->draw(p, b); });
                for (auto& c : px) c |= 0xff000000;
                starts.push_back({q, make_bitmap(px.data(), 480, 270)});
            }
            touch();
        }
        if (!n || !view.w || choosing) return;
        RECT q = where_();
        int w = q.right - q.left, hh = q.bottom - q.top;
        if (fresh || w != show_.w || hh != show_.h) fresh = false, show_.make(m, w, hh);
        P2 to{std::clamp((mx - q.left / s - view.w / 2) / (view.w / 2), -1.f, 1.f), std::clamp((my - view.cy()) / (view.h / 2), -1.f, 1.f)};
        if (mx < -1e5f) to = {};
        show_.step(beat ? std::min(.2f, (t - beat) / 1000.f) : .03f, to), beat = t;
        if (dirty || moving) return; // it is painted anyway in a moment
        onto(), push(&q);
    }
    static Workshop* win;
};
Workshop* Workshop::win = nullptr;
static void later_() { SetTimer(host, T_KEEP, 500, [](HWND h, UINT, UINT_PTR t, DWORD) { KillTimer(h, t); if (Workshop::win) Workshop::win->keep(); }); }
static void CALLBACK show_beat(HWND, UINT, UINT_PTR, DWORD) {
    auto* w = Workshop::win;
    if (!w || !w->shown) { KillTimer(host, T_SHOW); return; }
#ifndef BARQ_PROF
    if (IsIconic(w->h) || play.on || (GetForegroundWindow() != w->h && !w->fresh && !w->choosing)) return; // only for somebody who looks at it
#endif
    w->tick();
}
void Workshop::closed() { keep(), KillTimer(host, T_SHOW), dead = true; if (win == this) win = nullptr; }
void workshop_open(int k) {
    auto*& w = Workshop::win;
    if (!w) w = new Workshop, w->start(1080, 760, T(L"Workshop for moving wallpapers", L"ورشة الخلفيات المتحركة"));
    if (k) w->load(k);
    SetTimer(host, T_SHOW, 66, show_beat);
    w->show(true), activate(w->h);
}
void workshop_end() { if (Workshop::win) Workshop::win->keep(); }
#ifdef BARQ_PROF
void test_workshop(int l) {
    if (l == 70) { // the state as a file
        auto* w = Workshop::win;
        write_file(data_dir() + L"\\workshop.txt", w ? fmt(L"n %d sel %d undo %d told ", w->n, w->sel, (int)w->undo.size()).size() ? utf8(fmt(L"n %d sel %d undo %d told %s\n", w->n, w->sel, (int)w->undo.size(), w->told.c_str())) + made_write(w->m) : "" : "closed");
        return;
    }
    workshop_open(0);
    auto* w = Workshop::win;
    if (l >= 1 && l <= 6) w->make(made_starts()[l - 1]);
    if (l >= 20 && l < 40) w->pick(l - 20);
    if (l >= 40 && l < 60) w->add(l - 40);
    if (l == 60) w->back();
    if (l == 61) w->drop();
    if (l == 62) w->copy();
    if (l == 63) w->move_(w->sel, 1);
    if (l == 64) w->eye(w->sel);
    if (l == 65) w->choosing = true, w->touch();
    if (l == 66) w->adding = !w->adding, w->touch();
    if (l == 67) w->use(nullptr);
    if (l == 68) w->take(data_dir() + L"\\in.barqwall");
    if (l == 69) w->hide();
    if (l == 71) w->erase_();
    if (l == 72) w->surprise();
    if (l >= 1000) w->before(""), w->m = made_random(l - 1000), w->change(), w->pick(99);
}
#endif
