// OLED screens keep a trace of what stands still for a long time. What Barq shows all day therefore walks a few
// dots to and fro, gets faint while nobody is there, and the calm screen becomes black with a clock that wanders.
#include "core.h"

static constexpr UINT_PTR T_FAINT = 420;
static unsigned steps = 0;          // how far the walk has come
static float faint = 1;             // how strong everything is now
static bool away = false;           // nobody is there

static bool demo_on() { return cfg.b("oled.on", false); }
bool oled_on(HMONITOR m) {
    if (!demo_on()) return false;
    auto v = cfg.list("oled.screens");
    return v.empty() || std::find(v.begin(), v.end(), mon_name(m)) != v.end();
}
static int there_and_back(unsigned n, int far_) { // 0 1 2 1 0 -1 -2 -1 0 ...
    if (far_ < 1) return 0;
    int p = (int)(n % (4u * far_));
    return p <= far_ ? p : p <= 3 * far_ ? 2 * far_ - p : p - 4 * far_;
}
// Every step is one dot, sideways or up and down. Both ways have another length, so in the end every place is reached.
static P2 walk(unsigned n, int far_) { return {(float)there_and_back(n, far_), (float)there_and_back(n / 2, far_ + 1) * far_ / (far_ + 1)}; }
static int far_() { return std::clamp((int)cfg.f("oled.far", 4), 1, 12); }
P2 oled_shift(HMONITOR m) { // in dots of the screen
    if (!oled_on(m)) return {};
    return walk(steps, far_());
}
P2 oled_wander(HMONITOR m, float w, float h) { // for what may go far: anywhere within that room, in half a minute's steps
    if (!oled_on(m)) return {};
    float a = steps * 2.399963f, r = std::sqrt((steps % 23) / 23.f);
    return {w * r * cosf(a), h * r * sinf(a)};
}
float oled_faint(HMONITOR m) { return faint < 1 && oled_on(m) ? faint : 1; }
bool oled_black(HMONITOR m) { return oled_on(m) && cfg.b("oled.black", true); }

static void show_again() { for (auto* s : surfaces) if (s->stays && s->shown && !s->dirty) s->push(); }
static ULONGLONG alone() { // since when nobody touched anything, in ms
    LASTINPUTINFO l{sizeof l};
    GetLastInputInfo(&l);
#ifdef BARQ_PROF
    if (cfg.v.count("oled.alone")) return (ULONGLONG)cfg.f("oled.alone", 0);
#endif
    return GetTickCount() - l.dwTime;
}
static void CALLBACK breathe(HWND, UINT, UINT_PTR, DWORD) {
    float goal = away ? std::clamp(cfg.f("oled.faint", .25f), 0.f, 1.f) : 1;
    if (away && (alone() < 1500 || note_busy())) away = false, goal = 1; // what is told has to be seen
    if (faint != goal) faint = away ? std::max(goal, faint - .04f) : std::min(goal, faint + .25f), show_again();
    if (!away && faint >= 1) KillTimer(host, T_FAINT);
    else SetTimer(host, T_FAINT, faint == goal ? 250 : 40, breathe); // while it is faint: is somebody back?
}
void oled_tick(bool locked) {
    if (!demo_on()) { if (faint < 1) away = false, breathe(nullptr, 0, 0, 0); return; }
    static ULONGLONG last = 0;
    ULONGLONG now = GetTickCount64();
    if (float min_ = std::clamp(cfg.f("oled.min", 1), .05f, 30.f); now - last >= min_ * 60000 || !last) {
        last = now;
        if (++steps, !locked) {
            for (auto* s : surfaces) if (s->stays && s->shown) s->lays_itself ? s->touch() : s->push();
        }
    }
    if (!away && !locked && !calm_on && !note_busy() && cfg.b("oled.dim", true) && alone() > cfg.f("oled.after", 3) * 60000) away = true, breathe(nullptr, 0, 0, 0);
}
void oled_changed() { if (!demo_on()) away = false, faint = 1; for (auto* s : surfaces) if (s->stays && s->shown) s->touch(); }

void oled_rows(Surface& u, Rows& s) {
    s.head(T(L"Care for OLED screens", L"حماية شاشات OLED"));
    s.sw(T(L"Against burn-in", L"ضد حرق الشاشة"), T(L"For OLED and AMOLED: the bar, the dock and the cards move by a dot now and then, too little to notice.", L"لشاشات OLED و AMOLED: البار والدوك والكروت بيتحركوا نقطة كل شوي، وما بتنتبه عليهم."), "oled.on", false);
    if (!demo_on() && !gathering) return;
    screens_row(u, s, T(L"Which screens", L"أي شاشات"), T(L"1 is the main one", L"1 هي الرئيسية"), "oled.screens", true);
    s.num(T(L"How far", L"لوين"), T(L"In dots, to each side", L"بالنقاط، لكل جهة"), "oled.far", 1, 12, 4, L"%.0f");
    s.num(T(L"A step every", L"خطوة كل"), T(L"Minutes", L"دقايق"), "oled.min", 1, 15, 1, L"%.0f");
    s.sw(T(L"Faint while nobody is there", L"يخفّ لما ما يكون حدا"), T(L"Bar, dock and cards. The first touch of mouse or keyboard brings them back.", L"البار والدوك والكروت. أول لمسة للماوس أو الكيبورد بترجعهم."), "oled.dim", true);
    if (cfg.b("oled.dim", true)) s.num(T(L"Nobody is there after", L"ما في حدا بعد"), T(L"Minutes", L"دقايق"), "oled.after", 1, 30, 3, L"%.0f");
    s.sw(T(L"Black calm screen", L"شاشة هدوء سودا"), T(L"Dots that are black are switched off. The clock wanders from minute to minute.", L"النقطة السودا بتكون مطفية. والساعة بتتنقل من دقيقة لدقيقة."), "oled.black", true);
    u.text(T(L"This is for what Barq shows. Other programs and pictures that stand still for hours are not covered.", L"هاد للي بيعرضه برق. البرامج الثانية والصور اللي بتضل ساعات واقفة مش محسوبة."), {s.x + 4, s.y, s.w - 8, 40}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 44;
}

bool selftest_oled() {
    bool ok = true;
    for (int f = 1; f <= 12; ++f) {
        std::map<int, int> xs;
        P2 was = walk(0, f);
        ok &= was.x == 0 && was.y == 0;
        for (unsigned n = 1; n < 4000; ++n) {
            P2 p = walk(n, f);
            ok &= std::abs(p.x) <= f && std::abs(p.y) <= f && std::abs(p.x - was.x) <= 1 && std::abs(p.y - was.y) <= 1.01f; // never a jump
            ++xs[(int)p.x], was = p;
        }
        ok &= (int)xs.size() == 2 * f + 1;
    }
    return ok;
}

// ================================================================ which screens
void screens_row(Surface& u, Rows& s, const wstring& t, const wstring& sub, const char* key, bool all) {
    auto ms = demo ? vector<HMONITOR>{} : screens_all();
    if (ms.size() < 2) return;
    const float bw = 42, aw = all ? 74.f : 0;
    auto v = cfg.list(key);
    string k = key;
    Rc r = s.row(t, sub, 58, ms.size() * (bw + 6) + aw + 20);
    float at = r.r() - 12 - ms.size() * (bw + 6) + 6;
    for (size_t i = 0; i < ms.size(); ++i) {
        wstring n = mon_name(ms[i]);
        bool on = std::find(v.begin(), v.end(), n) != v.end();
        u.button(idw("scrow", wide(k) + n), {at + i * (bw + 6), r.cy() - 17, bw, 34}, 0, std::to_wstring(i + 1), [k, n, on] {
            auto w = cfg.list(k.c_str());
            if (on) std::erase(w, n); else w.push_back(n);
            cfg.setlist(k.c_str(), w);
        }, on);
    }
    if (all) u.button(idw("scall", wide(k)), {at - aw, r.cy() - 17, aw - 6, 34}, 0, T(L"All", L"الكل"), [k] { cfg.set(k.c_str(), wstring()); }, v.empty());
}
