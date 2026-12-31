// A character that grows: from an egg to a big one, with the work, the habits and the daily portion somebody
// finishes. It only ever grows. It is never sad, never hungry and never goes away; when nothing happens it sleeps.
// The levels are counted in Barq itself; the process of the characters only reads pet.grow.level.
#include "core.h"

static const float PI = 3.14159265f;
static const int need[] = {0, 3, 10, 22, 40, 65, 100, 145, 200, 270, 360}; // points for each level, a good day brings about ten
static const int TOP = (int)std::size(need) - 1;
int grow_level(int points) { int l = 0; while (l < TOP && points >= need[l + 1]) ++l; return l; }
float grow_scale(int l) { return l <= 0 ? .62f : .55f + .06f * std::min(l, TOP); } // an egg, then small to big
static const wchar_t* stage(int l) { return l == 0 ? T(L"An egg", L"بيضة") : l < 3 ? T(L"Just hatched", L"لسا فاقس") : l < 6 ? T(L"Growing", L"عم يكبر") : l < 9 ? T(L"Big", L"كبير") : l < TOP ? T(L"Very big", L"كبير كثير") : T(L"All grown up", L"كبر عالآخر"); }
static const wchar_t* gift(int l) { // what this level brings
    static const wchar_t* v[][2] = {{L"", L""}, {L"It hatches", L"بيفقس"}, {L"A scarf", L"لفحة"}, {L"A woolly hat", L"طاقية صوف"}, {L"Round glasses", L"نظارات مدوّرة"}, {L"A soft glow", L"وهج خفيف"}, {L"A somersault when you click it", L"شقلبة لما تكبس عليه"},
        {L"A star on the scarf", L"نجمة على اللفحة"}, {L"Sparkles when it runs", L"لمعات وهو يركض"}, {L"A glow in many colours", L"وهج بألوان كثيرة"}, {L"A little crown", L"تاج صغير"}};
    return T(v[std::clamp(l, 0, TOP)][0], v[std::clamp(l, 0, TOP)][1]);
}
static wstring who() { // the one that grows
    auto on = cfg.list("pet.list", L"cat");
    wstring w = cfg.s("pet.grow.who");
    if (!w.empty()) return w;
    for (auto& k : on) if (k.rfind(L"own:", 0)) return k;
    return L"cat";
}
int grow_of(const wstring& kind) { return cfg.b("pet.grow", false) && kind == who() ? std::clamp((int)cfg.f("pet.grow.level", 0), 0, TOP) : -1; }

// ================================================================ where the face is
// Everybody holds the head another way in every pose. The eyes say where it is: whoever paints them tells it here.
static struct { D2D1_MATRIX_3X2_F from; P2 a, b; int n = 0; bool on = false; } face;
void face_eye(Pic& p, float x, float y) {
    if (!face.on || face.n > 1) return;
    D2D1::Matrix3x2F m, back = *D2D1::Matrix3x2F::ReinterpretBaseType(&face.from);
    p.t->GetTransform(&m);
    if (!back.Invert()) return;
    D2D1_POINT_2F q = (m * back).TransformPoint({x, y});
    (face.n++ ? face.b : face.a) = {q.x, q.y};
}
struct Head { float hx, hy, hw, nx, ny, nw; }; // the hat and the scarf, seen from the eye behind
static Head head_of(const wstring& k) {
    if (k == L"chick") return {5, -16, 25, 3, 18, 34};
    if (k == L"man") return {-3, -21, 37, -2, 22, 26};
    if (k == L"zombie") return {-2, -17, 35, -2, 22, 26};
    if (k == L"robot") return {4, -16, 38, 3, 20, 26};
    if (k == L"ninja") return {-1, -18, 36, -2, 21, 26};
    if (k == L"dino") return {-3, -13, 27, -12, 26, 28};
    if (k == L"penguin") return {1, -19, 30, 0, 22, 50};
    if (k == L"ghost") return {3, -27, 37, 2, 24, 50};
    return {5, -14, k == L"dog" ? 28.f : 23.f, 3, 17, 33};
}
static unsigned wool(const wstring& k) { // a colour that this one can be seen with
    return k == L"cat" ? 0x3f8fd8 : k == L"dog" ? 0x2fa87a : k == L"chick" ? 0x5b7bea : k == L"zombie" ? 0xe8505b : k == L"dino" ? 0xf2617a : k == L"penguin" ? 0xffb52e : k == L"man" ? 0xe8505b : k == L"robot" ? 0xff8b3d : k == L"ninja" ? 0x35b6a4 : 0x7c6cf0;
}

static void star(Pic& p, float x, float y, float r, Col c, float deg = 0) {
    vector<P2> v;
    for (int i = 0; i < 10; ++i) { float a = (i * 36 + deg) * PI / 180, q = i % 2 ? r * .46f : r; v.push_back({x + sinf(a) * q, y - cosf(a) * q}); }
    p.shape(v, c, false);
}
static void spark_(Pic& p, float x, float y, float r, Col c) { p.shape({{x, y - r}, {x + r * .22f, y - r * .22f}, {x + r, y}, {x + r * .22f, y + r * .22f}, {x, y + r}, {x - r * .22f, y + r * .22f}, {x - r, y}, {x - r * .22f, y - r * .22f}}, c, false); }

static void egg(Pic& p, const wstring& k, const Pose& o) {
    static const std::map<wstring, std::pair<unsigned, unsigned>> cols = {{L"cat", {0xffe9cf, 0xf2a04a}}, {L"dog", {0xf6e6d0, 0xc98f5a}}, {L"chick", {0xfff6d8, 0xffcf3a}}, {L"man", {0xe3edff, 0x4a7dff}}, {L"robot", {0xe9edf4, 0x55d6c2}}, {L"zombie", {0xe4f0d4, 0x8a6fb0}},
        {L"dino", {0xe9f8d6, 0x5cc46a}}, {L"penguin", {0xe6ecff, 0x4a5c94}}, {L"ninja", {0xe4e6f2, 0xe8505b}}, {L"ghost", {0xf6f7ff, 0xa9b4ee}}};
    auto i = cols.find(k);
    Col base = rgb(i == cols.end() ? 0xf4eee6 : i->second.first), spot = rgb(i == cols.end() ? 0x9aa6d8 : i->second.second), dark = mix(base, spot, .35f);
    float rock = o.happy ? sinf(o.t * 14) * 12 : o.st == PET_HELD || o.st == PET_FALL ? sinf(o.t * 9) * 9 : o.st == PET_SLEEP ? 0 : std::max(0.f, sinf(o.t * 1.1f) - .55f) * sinf(o.t * 13) * 13; // now and then something moves inside
    p.push(60, 113, 1, 1, rock);
    auto shape = [&](float g, Col c) { p.shape({{0, -78 - g}, {-19 - g, -62 - g * .6f}, {-29 - g, -34}, {-24 - g * .8f, -10}, {0, 1}, {24 + g * .8f, -10}, {29 + g, -34}, {19 + g, -62 - g * .6f}}, c); };
    shape(0, dark), p.push(-1.5f, -2, .93f, .95f), shape(0, base), p.pop();
    for (auto& s : {Rc{-12, -52, 7, 6}, Rc{9, -61, 4.6f, 4.4f}, Rc{14, -34, 7.4f, 6.6f}, Rc{-9, -24, 5.6f, 5}, Rc{5, -13, 4.6f, 3.6f}, Rc{-20, -36, 3.4f, 3.6f}}) p.ell(s.x, s.y, s.w, s.h, fade(spot, .75f));
    p.ell(-10, -62, 5, 8.5f, rgb(0xffffff, .55f), 24);
    p.pop();
}

void grow_draw(Pic& p, const wstring& kind, const Pose& o, int l, bool wear, float cheer) { // in the 120 units of pet_draw; cheer: so long ago somebody clicked it
    if (l <= 0) return egg(p, kind, o);
    float in = .5f + .5f * sinf(o.t * 1.6f);
    if (wear && l >= 9) for (int i = 0; i < 3; ++i) { static const unsigned c[] = {0xff7ab8, 0x6fc3ff, 0xffd65c}; float a = o.t * .7f + i * 2.094f; p.glow(60 + cosf(a) * 13, 70 + sinf(a) * 11, 50 + in * 4, rgb(c[i], .42f)); }
    else if (wear && l >= 5) p.glow(60, 70, 54 + in * 5, rgb(0xffd98a, .5f));
    if (wear && l >= 8 && o.st == PET_RUN) for (int i = 0; i < 5; ++i) { float t = fmodf(o.t * 1.5f + i * .2f, 1); spark_(p, 30 - t * 32, 62 + (i * 37 % 44) - t * 5, 6.5f * sinf(t * PI), rgb(i % 2 ? 0xfff3b8 : 0xffd65c, sinf(t * PI))); }
    float f = l >= 6 && cheer >= 0 && (o.st == PET_SIT || o.st == PET_IDLE) ? cheer / .8f : 1; // the somersault
    if (f < 1) f = f * f * (3 - 2 * f), p.push(60, 74 - sinf(f * PI) * 16, 1, 1, f * 360), p.push(-60, -74);
    face = {}, face.on = true, p.t->GetTransform(&face.from);
    pet_draw(p, kind, o);
    face.on = false;
    if (wear && face.n > 1 && l >= 2) {
        Head h = head_of(kind);
        float dx = face.b.x - face.a.x, dy = face.b.y - face.a.y, deg = atan2f(dy, dx) * 180 / PI;
        Col c = rgb(wool(kind)), low = mix(c, rgb(0x10131f), .24f), light = mix(c, rgb(0xffffff), .82f);
        float z = o.st == PET_SLEEP && (kind == L"man" || kind == L"zombie" || kind == L"robot" || kind == L"ninja") ? .9f : 1, w;
        p.push(face.a.x, face.a.y, z, z, deg);
        // the scarf
        w = h.nw / 2;
        bool runs = o.st == PET_RUN || o.st == PET_FALL || o.st == PET_HELD;
        float wave = sinf(o.t * (runs ? 13.f : 2)) * (runs ? 4.f : 1.4f), away = runs ? 13.f : 0;
        if (o.st != PET_SLEEP) p.shape({{h.nx - w * .62f, h.ny - 1}, {h.nx - w * .30f, h.ny + 1}, {h.nx - w * .46f - away * .7f, h.ny + 15 - away * .7f + wave}, {h.nx - w * .62f - away, h.ny + 19 - away + wave}, {h.nx - w * .95f - away, h.ny + 16 - away + wave}}, low);
        p.curve({{h.nx - w, h.ny - 4.5f}, {h.nx - w * .45f, h.ny + .6f}, {h.nx, h.ny + 1.8f}, {h.nx + w * .5f, h.ny + .4f}, {h.nx + w * .96f, h.ny - 4.5f}}, 7.4f, c);
        for (int i = -1; i < 2; ++i) p.line(h.nx + i * w * .42f - 1, h.ny - 1.2f - std::abs(i) * 1.2f, h.nx + i * w * .42f + 1, h.ny + 3.4f - std::abs(i) * 1.2f, 1.6f, fade(light, .7f));
        if (l >= 7) p.ell(h.nx - w * .3f, h.ny + 2.6f, 6.4f, 6.4f, low), star(p, h.nx - w * .3f, h.ny + 2.8f, 6, rgb(0xffd65c));
        // glasses
        if (l >= 4 && o.st != PET_SLEEP) {
            float d = sqrtf(dx * dx + dy * dy), r = std::min(d / 2 - .4f, 7.4f);
            for (int e = 0; e < 2; ++e) {
                vector<P2> v;
                for (int i = 0; i <= 12; ++i) v.push_back({e * d + sinf(i * PI / 6) * r, cosf(i * PI / 6) * r});
                p.ell(e * d, 0, r, r, rgb(0xffffff, .16f)), p.curve(v, 1.9f, rgb(0x2b2f45));
            }
            p.line(r, -1, d - r, -1, 1.9f, rgb(0x2b2f45)), p.line(-r, -1, -r - 7, -3, 1.9f, rgb(0x2b2f45));
        }
        // the hat, or the crown; the ghost has a nightcap of its own when it sleeps
        if (l >= 3 && !(kind == L"ghost" && o.st == PET_SLEEP)) {
            w = h.hw / 2, p.push(h.hx, h.hy, 1, 1, -5);
            if (l >= TOP) {
                Col g = rgb(0xffc93c), g2 = rgb(0xe29a1c);
                float q = std::min(w, 14.f);
                p.shape({{-q, 1}, {-q - 1.5f, -12}, {-q * .5f, -6}, {0, -16}, {q * .5f, -6}, {q + 1.5f, -12}, {q, 1}}, g, false), p.line(-q + 1, .6f, q - 1, .6f, 3.4f, g2);
                for (int i = -1; i < 2; ++i) p.ell(i * (q + 1.5f), i ? -13.f : -17.f, 2.3f, 2.3f, rgb(i ? 0x7fd8ff : 0xff6f91));
            } else {
                p.shape({{-w * .93f, 0}, {-w * .82f, -w * .62f}, {-w * .3f, -w * .98f}, {w * .3f, -w * .98f}, {w * .82f, -w * .62f}, {w * .93f, 0}}, c);
                for (int i = -1; i < 2; ++i) p.curve({{i * w * .46f, -2}, {i * w * .38f, -w * .55f}, {i * w * .16f, -w * .9f}}, 1.7f, low);
                p.line(-w + 1, 0, w - 1, 0, 6.6f, light), p.ell(0, -w * 1.06f, 5.2f, 5.2f, light), p.ell(1.2f, -w * 1.06f + 1, 3.6f, 3.6f, mix(light, c, .16f));
            }
            p.pop();
        }
        p.pop();
    }
    if (f < 1) p.pop(), p.pop();
}

// ================================================================ the counting, in Barq
static int from_day() { return _wtoi(cfg.s("pet.grow.from").c_str()); } // too long for a float
static int points() { return deeds_points(from_day()); }
static wstring name_() { wstring n = trim(cfg.s("pet.grow.name")); if (!n.empty()) return n; for (auto& k : pet_kinds) if (k.id == who()) return T(k.en, k.arb); return T(L"Your friend", L"صاحبك"); }
void grow_look(bool say) {
    if (!cfg.b("pet.grow", false) || demo) return;
    int now = grow_level(points()), was = (int)cfg.f("pet.grow.level", 0);
    if (now > was) { // it never gets smaller again, also when something is taken back
        cfg.set("pet.grow.level", (float)now);
        if (say && cfg.b("pet.grow.say", true)) note_say({now == 1 ? L"\U0001F423" : L"\U0001F331", 0, now == 1 ? name_() + T(L" has hatched", L" فقس") : name_() + fmt(T(L" is level %d now", L" صار بالمستوى %d"), now), now == 1 ? T(L"Thanks to what you got done", L"بفضل اللي خلّصته") : gift(now), {0, 0, 0, 0}, false, grow_open}, 7000);
    }
    grow_touch();
}
void grow_changed(const string& k) {
    static bool in = false;
    if (demo || in || k.rfind("pet.grow", 0)) return;
    in = true;
    if (k == "pet.grow" && cfg.b("pet.grow", false)) {
        if (!from_day()) cfg.set("pet.grow.from", std::to_wstring(day_stamp(today()))); // what was before does not count
        cfg.set("pet.grow.who", who());
        auto v = cfg.list("pet.list", L"cat");
        if (!cfg.b("pet.on", false)) v = {who()}, cfg.setlist("pet.list", v), cfg.set("pet.on", true); // nobody was there: only this one comes
        else if (std::find(v.begin(), v.end(), who()) == v.end()) v.insert(v.begin(), who()), cfg.setlist("pet.list", v);
    }
    in = false, grow_touch();
}

// ================================================================ its page
namespace {
struct GrowWin : WinFrame {
    Edit name_e;
    ULONGLONG hi = 0;
    GrowWin() : WinFrame(0xEB51, T(L"It grows with you", L"بيكبر معك")) { name_e.right = ar, name_e.put(cfg.s("pet.grow.name")), name_e.changed = [this] { wstring n = name_e.t.substr(0, 24); std::erase(n, L'\n'), cfg.set("pet.grow.name", n); }; }
    void closed() override;
    void bring(Rc r, const wchar_t* emo, const wchar_t* t, const wstring& sub) {
        fill(r, 14 * th.radius, th.fill), emoji(emo, {r.x + 12, r.y, 30, r.h}, 18);
        text(t, {r.x + 52, r.cy() - 20, r.w - 64, 20}, 14, th.text, LEFT, 600), text(sub, {r.x + 52, r.cy() + 1, r.w - 64, 18}, 12, th.dim);
    }
    void paint() override {
        Rc r = frame_();
        bool on = cfg.b("pet.grow", false) || demo;
        int l = demo ? 6 : std::clamp((int)cfg.f("pet.grow.level", 0), 0, TOP), pts = demo ? 118 : points();
        wstring k = who();
        // the one itself
        Rc a{r.x, r.y, 270, 316};
        Col c = rgb(wool(k));
        fill(a, 22 * th.radius, th.fill);
        pic(a, a.w, [&](Pic& p) { p.glow(a.w / 2, 170, 128, fade(c, th.light ? .26f : .34f)), p.ell(a.w / 2, 262, 74, 9, rgb(0x080a14, th.light ? .10f : .26f)); });
        Pose o;
        float h1 = (GetTickCount64() - hi) / 1000.f;
        bool cheer = hi && h1 < 1.9f;
        o.t = cheer ? h1 : .8f, o.happy = cheer, o.st = cheer ? PET_SIT : l ? PET_IDLE : PET_SIT;
        if (cheer) set_to(id("lives"), 0), to(id("lives"), 1); // moves only while it is happy
        float z = 262 * std::max(.5f, grow_scale(on ? l : 0) / 1.15f);
        pic({a.cx() - z / 2, a.y + 264 - z * 114 / 120, z, z * 130 / 120}, 120, [&](Pic& p) { grow_draw(p, k, o, on ? l : 0, cfg.b("pet.grow.wear", true), cheer ? h1 : -1); });
        hit(id("hug"), {a.x, a.y, a.w, 270}, [this](const Ev&) { hi = GetTickCount64(), touch(); }, CLICK, T(L"Say hello", L"سلّم عليه"));
        text(fmt(T(L"Level %d", L"المستوى %d"), on ? l : 0) + L"  ·  " + stage(on ? l : 0), {a.x + 10, a.b() - 40, a.w - 20, 26}, 14, th.text, CENTER, 700);
        // name, and how far it is
        float x = a.r() + 22, w = r.r() - x, y = r.y;
        field(id("gname"), {x, y, w, 42}, name_e, name_(), 0xE70F), y += 54;
        if (!on) {
            text(T(L"It is still waiting. Switch it on, and it begins as an egg.", L"لسا بيستنى. شغّله وبيبلّش من بيضة."), {x + 2, y, w, 44}, 14, th.dim, LEFT, 500, TF_WRAP), y += 52;
            button(id("gon"), {x, y, 170, 40}, 0xE768, T(L"Let it grow", L"خليه يكبر"), [this] { cfg.set("pet.grow", true), touch(); }, true), y += 54;
        } else {
            bool top = l >= TOP;
            float f = top ? 1 : std::clamp((pts - need[l]) / (float)(need[l + 1] - need[l]), 0.f, 1.f);
            text(top ? T(L"It has everything now", L"صار عنده كل إشي") : T(L"On the way to the next level", L"بالطريق للمستوى الجاي"), {x + 2, y, w, 22}, 13, th.dim, LEFT, 600), y += 28;
            fill({x, y, w, 12}, 6, th.fill2), fill({x, y, std::max(12.f, w * to(id("gf"), f, 10)), 12}, 6, c), y += 22;
            if (!top) text(wstring(T(L"Next: ", L"الجاي: ")) + gift(l + 1), {x + 2, y, w, 22}, 14, th.text, LEFT, 650);
            y += 32;
        }
        text(T(L"What makes it grow", L"شو بيكبّره"), {x + 2, y, w, 22}, 13, th.accent, LEFT, 700), y += 28;
        int foc = demo ? 2 : deeds_today(L"focus"), hab = demo ? 3 : deeds_today(L"habit");
        bring({x, y, w, 52}, L"\U0001F3AF", T(L"A finished turn of focus", L"جولة تركيز كاملة"), on && foc ? fmt(T(L"%d today", L"%d اليوم"), foc) : wstring(T(L"From the timer or the home panel", L"من المؤقت أو من لوحة الهوم"))), y += 58;
        bring({x, y, w, 52}, L"\U0001F331", T(L"A habit you tick off", L"عادة بتعلّم عليها"), on && hab ? fmt(T(L"%d today", L"%d اليوم"), hab) : wstring(habit_names().empty() ? T(L"Write some down under Cards", L"اكتبها من صفحة البطاقات") : T(L"On the habits card", L"من بطاقة العادات"))), y += 58;
        text(T(L"Your daily portion counts too, quietly.", L"ووِردك اليومي محسوب كمان، بهدوء."), {x + 2, y, w, 20}, 12.5f, th.dim), y += 24;
        // every level
        float ly = std::max(a.b(), y) + 14, cw = r.w / (TOP + 1);
        for (int i = 0; i <= TOP; ++i) {
            Rc q{r.x + i * cw, ly, cw, 84};
            bool there = on && i <= l;
            uint64_t kk = id("glev", i);
            Rc b{q.cx() - 23, q.y, 46, 46};
            fill(b, 23, there ? fade(c, .30f) : th.fill);
            if (on && i == l) stroke(b.in(-2), 25, c, 2);
            Pose s;
            s.st = PET_IDLE, s.t = .8f;
            float e = 52 * std::max(.6f, grow_scale(i) / 1.15f);
            if (there) pic({b.cx() - e / 2, b.b() - 4 - e * .95f, e, e * 1.05f}, 120, [&](Pic& p) { p.push(0, 0), grow_draw(p, k, s, i, true), p.pop(); });
            else glyph(0xE72E, b, 13, fade(th.dim, .7f));
            text(std::to_wstring(i), {q.x, q.y + 50, q.w, 18}, 12, there ? th.text : th.dim, CENTER, there ? 700 : 500);
            hit(kk, {q.x, q.y, q.w, 68}, nullptr, CLICK, i ? gift(i) : T(L"An egg", L"بيضة"));
        }
        text(T(L"It never gets smaller, and it never waits for you. On quiet days it just sleeps.", L"ما بيصغر أبداً، وما بيزعل منك. وبالأيام الهادية بس بينام."), {r.x + 2, ly + 74, r.w, 22}, 12.5f, th.dim, CENTER);
    }
};
}
static GrowWin* win = nullptr;
void GrowWin::closed() { dead = true; if (win == this) win = nullptr; }
void grow_touch() { if (win && !win->dead) win->touch(); }
void grow_open() {
    if (!win) win = new GrowWin, win->start(746, 572, T(L"It grows with you", L"بيكبر معك"));
    win->show(true), activate(win->h);
}
void grow_tick() { // a new day: the numbers of today begin again
    static int day = 0;
    if (int d = day_stamp(today()); d != day) day = d, grow_touch();
}
void grow_rows(Surface& u, Rows& s) {
    s.head(T(L"One that grows with you", L"واحد بيكبر معك"));
    s.sw(T(L"Let one of them grow", L"خلي واحد منهم يكبر"), T(L"From an egg to big, with your focus turns and habits. It is never sad and never leaves.", L"من بيضة لكبير، مع جولات تركيزك وعاداتك. ما بيزعل وما بيروح أبداً."), "pet.grow", false);
    if (!cfg.b("pet.grow", false)) return;
    vector<std::pair<const wchar_t*, const wchar_t*>> o;
    for (auto& k : cfg.list("pet.list", L"cat")) for (auto& q : pet_kinds) if (k == q.id && o.size() < 5) o.push_back({q.id, T(q.en, q.arb)});
    if (o.size() > 1) s.pick(T(L"Which one", L"مين اللي بيكبر"), T(L"Another one goes on at the same level", L"لو غيّرته، الثاني بيكمّل من نفس المستوى"), "pet.grow.who", L"", o, std::min(s.w * .62f, o.size() * 96.f));
    s.sw(T(L"What it wears", L"شو بيلبس"), T(L"Scarf, hat, glasses and glow", L"اللفحة والطاقية والنظارات والوهج"), "pet.grow.wear", true);
    s.sw(T(L"Tell me about a new level", L"خبّرني لما يصير بمستوى جديد"), T(L"One short word in the island", L"كلمة قصيرة بالجزيرة"), "pet.grow.say", true);
    u.button(id("gopen"), {s.x, s.y, 220, 38}, 0xEB51, T(L"Show its page", L"افتح صفحته"), grow_open, true), s.y += 48;
}

bool selftest_grow() {
    bool ok = grow_level(0) == 0 && grow_level(2) == 0 && grow_level(3) == 1 && grow_level(9) == 1 && grow_level(359) == TOP - 1 && grow_level(100000) == TOP;
    for (int i = 1; i <= TOP; ++i) ok &= need[i] > need[i - 1] && grow_scale(i) > (i > 1 ? grow_scale(i - 1) : 0) && grow_level(need[i]) == i && grow_level(need[i] - 1) == i - 1;
    for (auto& k : pet_kinds) for (int st = 0; st <= PET_FALL; ++st) { // everybody's face is found in every pose, and nothing hangs out of the window of the character
        Pose o;
        o.st = st, o.t = 1, o.phase = 1;
        auto v = pic_pixels(150, 160, [&](Pic& p) { p.push(15, 40), grow_draw(p, k.id, o, 3, true), p.pop(); });
        auto bare = pic_pixels(150, 160, [&](Pic& p) { p.push(15, 40), pet_draw(p, k.id, o), p.pop(); });
        int more = 0, edge = 0;
        for (int y = 0; y < 160; ++y) for (int x = 0; x < 150; ++x) more += v[y * 150 + x] != bare[y * 150 + x], edge += (!x || x == 149 || !y) && v[y * 150 + x] >> 24;
        bool fine = face.n == 2 && more > 150 && !edge;
#ifdef BARQ_PROF
        if (!fine) wprintf(L"  grow %s pose %d: eyes %d, changed %d, at the edge %d\n", k.id, st, face.n, more, edge);
#endif
        ok &= fine;
    }
    for (int st = 0; st <= PET_FALL; ++st) { Pose o; o.st = st, o.t = 2; auto v = pic_pixels(120, 120, [&](Pic& p) { grow_draw(p, L"cat", o, 0, true); }); int n = 0; for (auto x : v) n += x >> 24 > 0; ok &= n > 2500; }
    return ok;
}
#ifdef BARQ_PROF
void test_grow(int n) {
    if (n == 0) { // everybody with everything, in a file
        const int W = 1560, H = 12 + 150 * (int)pet_kinds.size();
        auto px = pic_pixels(W, H, [&](Pic& p) {
            p.rect({0, 0, (float)W, (float)H}, rgb(0x4a5a78));
            for (int y = 0; y < (int)pet_kinds.size(); ++y) for (int x = 0; x < 12; ++x) {
                Pose o;
                o.st = x < 6 ? PET_IDLE : x - 5, o.t = 1.1f, o.phase = 1.2f;
                if (x == 11) o.st = PET_SIT, o.t = .3f, o.happy = true;
                static const int lv[] = {0, 1, 3, 5, 9, 10, 8, 8, 4, 7, 10, 7};
                p.push(6 + x * 130.f, 24 + y * 150.f), grow_draw(p, pet_kinds[y].id, o, lv[x], true, x == 11 ? .25f : -1), p.pop();
            }
        });
        for (auto& x : px) x |= 0xff000000;
        save_shot(data_dir() + L"\\grow.png", {}, W, H, &px);
    }
    if (n >= 100 && n < 200) for (int i = 0; i < n - 100; ++i) deed(L"focus", 1);
    if (n >= 200 && n < 300) cfg.set("pet.grow.level", (float)(n - 200));
    if (n == 300 && win) win->hi = GetTickCount64(), win->touch();
}
#endif
